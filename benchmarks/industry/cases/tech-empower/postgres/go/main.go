// TechEmpower FrameworkBenchmarks entry (PostgreSQL, Go, stdlib only).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/db                   -> one random world row as JSON
//	/queries?queries=N    -> N random world rows as a JSON array (N clamped 1..500)
//	/fortunes             -> all fortunes (+1 added) sorted by message, HTML table
//	/updates?queries=N    -> N random world rows updated with new random numbers, JSON array
//
// Pooling: PostgreSQL connections are pooled (buffered channel of up to the worker count,
// created lazily; one checkout per DB-backed HTTP request held across that
// request's pipelined queries, returned after use, discarded on error,
// blocking when exhausted).
//
// Env:
//
//	PORT              listen port (default 8080; argv[1], when present, wins)
//	CP3_PG_HOST       PostgreSQL host (default 127.0.0.1)
//	CP3_PG_PORT       PostgreSQL port (default 5432)
//	CP3_PG_DB         PostgreSQL database (default helloworld)
//	CP3_PG_USER       PostgreSQL user (default postgres)
//	CP3_PG_PASSWORD   PostgreSQL password (default postgres)
//
// Build: go build -o app .
// Run:   set PORT=8080 && set CP3_PG_HOST=127.0.0.1 ... (see above) && app
//
// Deviation: no external PostgreSQL driver is used (spec/constraint: stdlib
// only). Instead this file implements a minimal PostgreSQL wire-protocol
// client over net.Conn supporting trust (AuthenticationOk) and cleartext
// password authentication only â€” no MD5, SCRAM, or TLS. Connections are
// pooled (max worker count, see pgPool below) and the queries for one HTTP request
// are pipelined on its single checkout.
package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"log"
	"math/rand/v2"
	"net"
	"net/http"
	"os"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"time"
)

// ---- configuration -------------------------------------------------------

type pgConfig struct {
	host     string
	port     string
	db       string
	user     string
	password string
}

func connectionLimit() int {
	n, err := strconv.Atoi(os.Getenv("CP3_WORKERS"))
	if err != nil || n < 1 {
		return runtime.NumCPU()
	}
	return n
}

func envOr(key, def string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return def
}

func loadPGConfig() pgConfig {
	return pgConfig{
		host:     envOr("CP3_PG_HOST", "127.0.0.1"),
		port:     envOr("CP3_PG_PORT", "5432"),
		db:       envOr("CP3_PG_DB", "helloworld"),
		user:     envOr("CP3_PG_USER", "postgres"),
		password: envOr("CP3_PG_PASSWORD", "postgres"),
	}
}

// ---- minimal PostgreSQL wire-protocol client -----------------------------

type pgClient struct {
	conn net.Conn
	cfg  pgConfig
}

// readMessage reads one backend message: 1 type byte + int32 length
// (length includes itself, excludes the type byte), then the payload.
func readMessage(conn net.Conn) (byte, []byte, error) {
	var header [5]byte
	if _, err := io.ReadFull(conn, header[:]); err != nil {
		return 0, nil, err
	}
	length := int(binary.BigEndian.Uint32(header[1:5]))
	if length < 4 {
		return 0, nil, fmt.Errorf("invalid backend message length %d", length)
	}
	payload := make([]byte, length-4)
	if _, err := io.ReadFull(conn, payload); err != nil {
		return 0, nil, err
	}
	return header[0], payload, nil
}

func writeMessage(conn net.Conn, typ byte, payload []byte) error {
	var header [5]byte
	header[0] = typ
	binary.BigEndian.PutUint32(header[1:5], uint32(len(payload)+4))
	if _, err := conn.Write(header[:]); err != nil {
		return err
	}
	if len(payload) > 0 {
		if _, err := conn.Write(payload); err != nil {
			return err
		}
	}
	return nil
}

// parseErrorMessage extracts the 'M' (message) field from an ErrorResponse.
func parseErrorMessage(payload []byte) string {
	for len(payload) > 0 {
		code := payload[0]
		payload = payload[1:]
		if code == 0 {
			break
		}
		end := bytes.IndexByte(payload, 0)
		if end < 0 {
			break
		}
		if code == 'M' {
			return string(payload[:end])
		}
		payload = payload[end+1:]
	}
	return "unknown PostgreSQL error"
}

// connect dials PostgreSQL and performs the startup / authentication
// exchange (trust / AuthenticationOk, or cleartext password).
func connect(cfg pgConfig) (*pgClient, error) {
	addr := net.JoinHostPort(cfg.host, cfg.port)
	conn, err := net.DialTimeout("tcp", addr, 10*time.Second)
	if err != nil {
		return nil, err
	}
	c := &pgClient{conn: conn, cfg: cfg}
	if err := c.startup(); err != nil {
		conn.Close()
		return nil, err
	}
	return c, nil
}

func (c *pgClient) startup() error {
	// StartupMessage: int32 total length, int32 protocol 3.0 (196608),
	// then user\0<user>\0database\0<db>\0\0.
	var body bytes.Buffer
	_ = binary.Write(&body, binary.BigEndian, int32(196608))
	body.WriteString("user\x00" + c.cfg.user + "\x00")
	body.WriteString("database\x00" + c.cfg.db + "\x00")
	body.WriteByte(0)

	var msg bytes.Buffer
	_ = binary.Write(&msg, binary.BigEndian, int32(body.Len()+4))
	msg.Write(body.Bytes())
	if _, err := c.conn.Write(msg.Bytes()); err != nil {
		return err
	}

	for {
		typ, payload, err := readMessage(c.conn)
		if err != nil {
			return err
		}
		switch typ {
		case 'R': // Authentication
			if len(payload) < 4 {
				return fmt.Errorf("short authentication message")
			}
			code := int32(binary.BigEndian.Uint32(payload[:4]))
			switch code {
			case 0: // AuthenticationOk
			case 3: // cleartext password
				if err := writeMessage(c.conn, 'p',
					append([]byte(c.cfg.password), 0)); err != nil {
					return err
				}
			default:
				return fmt.Errorf(
					"unsupported PostgreSQL authentication method %d (only trust/cleartext supported)", code)
			}
		case 'E': // ErrorResponse
			return fmt.Errorf("PostgreSQL startup error: %s", parseErrorMessage(payload))
		case 'S', 'K', 'N': // ParameterStatus, BackendKeyData, NoticeResponse: skip
		case 'Z': // ReadyForQuery
			return nil
		default: // skip anything else
		}
	}
}

// query runs one Simple Query and returns the DataRow values
// (nil columns are reported as "").
func (c *pgClient) query(sql string) ([][]string, error) {
	if err := c.sendQueries([]string{sql}); err != nil {
		return nil, err
	}
	return c.readResult()
}

// Frame each statement separately. The caller drains one ReadyForQuery
// per statement or discards the connection on failure.
func (c *pgClient) sendQueries(statements []string) error {
	var buf []byte
	for _, sql := range statements {
		buf = append(buf, 'Q')
		buf = binary.BigEndian.AppendUint32(buf, uint32(len(sql)+5))
		buf = append(buf, sql...)
		buf = append(buf, 0)
	}
	_, err := c.conn.Write(buf)
	return err
}

func (c *pgClient) readResult() ([][]string, error) {
	var rows [][]string
	var queryErr error
	for {
		typ, payload, err := readMessage(c.conn)
		if err != nil {
			return nil, err
		}
		switch typ {
		case 'D': // DataRow
			row, err := parseDataRow(payload)
			if err != nil {
				return nil, err
			}
			rows = append(rows, row)
		case 'E': // ErrorResponse: record, keep draining until 'Z'
			if queryErr == nil {
				queryErr = fmt.Errorf("PostgreSQL error: %s", parseErrorMessage(payload))
			}
		case 'Z': // ReadyForQuery
			if queryErr != nil {
				return nil, queryErr
			}
			return rows, nil
		default: // 'T' RowDescription, 'C' CommandComplete, 'N' Notice, etc.: skip
		}
	}
}

func parseDataRow(payload []byte) ([]string, error) {
	if len(payload) < 2 {
		return nil, fmt.Errorf("short DataRow message")
	}
	nfields := int(int16(binary.BigEndian.Uint16(payload[:2])))
	payload = payload[2:]
	row := make([]string, 0, nfields)
	for i := 0; i < nfields; i++ {
		if len(payload) < 4 {
			return nil, fmt.Errorf("short DataRow column header")
		}
		clen := int(int32(binary.BigEndian.Uint32(payload[:4])))
		payload = payload[4:]
		if clen < 0 { // -1: NULL
			row = append(row, "")
			continue
		}
		if len(payload) < clen {
			return nil, fmt.Errorf("short DataRow column value")
		}
		row = append(row, string(payload[:clen]))
		payload = payload[clen:]
	}
	return row, nil
}

// close sends Terminate and closes the connection.
func (c *pgClient) close() {
	_ = writeMessage(c.conn, 'X', nil)
	c.conn.Close()
}

// ---- PostgreSQL connection pool (max worker count, lazy, blocking) ------------------
//
// A slot semaphore (capacity equal to the worker count) bounds how many connections exist; the
// idle channel holds returned connections. checkout blocks when all slots are
// in use. checkin hands a healthy connection back for reuse; discard closes
// a failed one and frees its slot (the next checkout reconnects).

type pgPool struct {
	cfg   pgConfig
	slots chan struct{}
	idle  chan *pgClient
}

func newPGPool(cfg pgConfig) *pgPool {
	slots := make(chan struct{}, connectionLimit())
	for i := 0; i < cap(slots); i++ {
		slots <- struct{}{}
	}
	return &pgPool{cfg: cfg, slots: slots, idle: make(chan *pgClient, connectionLimit())}
}

func (p *pgPool) checkout() (*pgClient, error) {
	<-p.slots // block while all connections are in use
	select {
	case c := <-p.idle:
		return c, nil
	default:
	}
	c, err := connect(p.cfg)
	if err != nil {
		p.slots <- struct{}{}
		return nil, err
	}
	return c, nil
}

func (p *pgPool) checkin(c *pgClient) {
	p.idle <- c
	p.slots <- struct{}{}
}

func (p *pgPool) discard(c *pgClient) {
	c.close()
	p.slots <- struct{}{}
}

// ---- HTTP helpers --------------------------------------------------------

func internalError(w http.ResponseWriter, err error) {
	log.Printf("error: %v", err)
	w.Header().Set("Content-Type", "text/plain")
	w.WriteHeader(http.StatusInternalServerError)
	_, _ = w.Write([]byte("Internal Server Error"))
}

// clampQueries parses ?queries=N: missing/invalid/<1 => 1, >500 => 500.
func clampQueries(r *http.Request) int {
	n, err := strconv.Atoi(r.URL.Query().Get("queries"))
	if err != nil || n < 1 {
		return 1
	}
	if n > 500 {
		return 500
	}
	return n
}

// randomID returns a random world id in 1..10000.
func randomID() int {
	return rand.IntN(10000) + 1
}

func fetchWorld(c *pgClient, id int) (int, int, error) {
	worlds, err := fetchWorlds(c, []int{id})
	if err != nil {
		return 0, 0, err
	}
	return worlds[0][0], worlds[0][1], nil
}

func fetchWorlds(c *pgClient, ids []int) ([][2]int, error) {
	statements := make([]string, len(ids))
	for i, id := range ids {
		statements[i] = fmt.Sprintf("SELECT id, randomnumber FROM world WHERE id=%d", id)
	}
	if err := c.sendQueries(statements); err != nil {
		return nil, err
	}
	worlds := make([][2]int, len(ids))
	for i, id := range ids {
		rid, rn, err := readWorld(c, id)
		if err != nil {
			return nil, err
		}
		worlds[i] = [2]int{rid, rn}
	}
	return worlds, nil
}

func readWorld(c *pgClient, id int) (int, int, error) {
	rows, err := c.readResult()
	if err != nil {
		return 0, 0, err
	}
	if len(rows) == 0 || len(rows[0]) < 2 {
		return 0, 0, fmt.Errorf("no world row for id %d", id)
	}
	rid, err := strconv.Atoi(rows[0][0])
	if err != nil {
		return 0, 0, err
	}
	rn, err := strconv.Atoi(rows[0][1])
	if err != nil {
		return 0, 0, err
	}
	return rid, rn, nil
}

func worldJSON(id, randomNumber int) string {
	return fmt.Sprintf(`{"id":%d,"randomNumber":%d}`, id, randomNumber)
}

// escapeHTML escapes &, <, >, " and ' (& first, so nothing is double-escaped).
func escapeHTML(s string) string {
	var b strings.Builder
	b.Grow(len(s))
	for i := 0; i < len(s); i++ {
		switch s[i] {
		case '&':
			b.WriteString("&amp;")
		case '<':
			b.WriteString("&lt;")
		case '>':
			b.WriteString("&gt;")
		case '"':
			b.WriteString("&quot;")
		case '\'':
			b.WriteString("&#x27;")
		default:
			b.WriteByte(s[i])
		}
	}
	return b.String()
}

// ---- handlers ------------------------------------------------------------

type server struct {
	pool *pgPool
}

func (s *server) db(w http.ResponseWriter, r *http.Request) {
	client, err := s.pool.checkout()
	if err != nil {
		internalError(w, err)
		return
	}
	ok := false
	defer func() {
		if ok {
			s.pool.checkin(client)
		} else {
			s.pool.discard(client)
		}
	}()

	id, randomNumber, err := fetchWorld(client, randomID())
	if err != nil {
		internalError(w, err)
		return
	}
	ok = true
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(worldJSON(id, randomNumber)))
}

func (s *server) queries(w http.ResponseWriter, r *http.Request) {
	n := clampQueries(r)

	client, err := s.pool.checkout()
	if err != nil {
		internalError(w, err)
		return
	}
	ok := false
	defer func() {
		if ok {
			s.pool.checkin(client)
		} else {
			s.pool.discard(client)
		}
	}()

	var b strings.Builder
	b.WriteByte('[')
	ids := make([]int, n)
	for i := range ids {
		ids[i] = randomID()
	}
	worlds, err := fetchWorlds(client, ids)
	if err != nil {
		internalError(w, err)
		return
	}
	for i, row := range worlds {
		if i > 0 {
			b.WriteByte(',')
		}
		b.WriteString(worldJSON(row[0], row[1]))
	}
	b.WriteByte(']')
	ok = true

	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(b.String()))
}

type fortune struct {
	id      string
	message string
}

func (s *server) fortunes(w http.ResponseWriter, r *http.Request) {
	client, err := s.pool.checkout()
	if err != nil {
		internalError(w, err)
		return
	}
	ok := false
	defer func() {
		if ok {
			s.pool.checkin(client)
		} else {
			s.pool.discard(client)
		}
	}()

	rows, err := client.query("SELECT id, message FROM fortune")
	if err != nil {
		internalError(w, err)
		return
	}
	ok = true
	fortunes := make([]fortune, 0, len(rows)+1)
	for _, row := range rows {
		if len(row) < 2 {
			continue
		}
		fortunes = append(fortunes, fortune{id: row[0], message: row[1]})
	}
	fortunes = append(fortunes, fortune{
		id:      "0",
		message: "Additional fortune added at request time.",
	})
	sort.Slice(fortunes, func(i, j int) bool {
		return fortunes[i].message < fortunes[j].message
	})

	var b strings.Builder
	b.WriteString("<!DOCTYPE html><html><head><title>Fortunes</title></head>" +
		"<body><table><tr><th>id</th><th>message</th></tr>")
	for _, f := range fortunes {
		b.WriteString("<tr><td>")
		b.WriteString(f.id)
		b.WriteString("</td><td>")
		b.WriteString(escapeHTML(f.message))
		b.WriteString("</td></tr>")
	}
	b.WriteString("</table></body></html>")

	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(b.String()))
}

func (s *server) updates(w http.ResponseWriter, r *http.Request) {
	n := clampQueries(r)

	client, err := s.pool.checkout()
	if err != nil {
		internalError(w, err)
		return
	}
	ok := false
	defer func() {
		if ok {
			s.pool.checkin(client)
		} else {
			s.pool.discard(client)
		}
	}()

	var b strings.Builder
	b.WriteByte('[')
	ids := make([]int, n)
	for i := range ids {
		ids[i] = randomID()
	}
	worlds, err := fetchWorlds(client, ids)
	if err != nil {
		internalError(w, err)
		return
	}
	writes := make([]string, n)
	for i := range worlds {
		worlds[i][1] = rand.IntN(10000) + 1
		writes[i] = fmt.Sprintf("UPDATE world SET randomnumber=%d WHERE id=%d", worlds[i][1], worlds[i][0])
	}
	if err := client.sendQueries(writes); err != nil {
		internalError(w, err)
		return
	}
	for range writes {
		if _, err := client.readResult(); err != nil {
			internalError(w, err)
			return
		}
	}
	for i, row := range worlds {
		if i > 0 {
			b.WriteByte(',')
		}
		b.WriteString(worldJSON(row[0], row[1]))
	}
	b.WriteByte(']')
	ok = true

	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(b.String()))
}

// ---- main ----------------------------------------------------------------

func main() {
	s := &server{pool: newPGPool(loadPGConfig())}

	mux := http.NewServeMux()
	mux.HandleFunc("GET /db", s.db)
	mux.HandleFunc("GET /queries", s.queries)
	mux.HandleFunc("GET /fortunes", s.fortunes)
	mux.HandleFunc("GET /updates", s.updates)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(http.ListenAndServe(addr, mux))
}
