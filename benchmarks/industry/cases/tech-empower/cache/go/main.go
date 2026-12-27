// TechEmpower FrameworkBenchmarks entry (PostgreSQL, Go, stdlib only).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/cached-queries?queries=N -> like /queries, but each randomNumber comes from
//	                           Redis (key "world:<id>") when cached, falling back
//	                           to PostgreSQL on a miss (then populating the cache);
//	                           Redis errors are treated as misses (N clamped 1..500).
//	Anything else            -> 404.
//
// Pooling: PostgreSQL connections are pooled (buffered channel of up to the worker count,
// created lazily; one checkout per DB-backed HTTP request held across that
// request's sequential queries, returned after use, discarded on error,
// blocking when exhausted). Redis reuses up to the worker count.
//
// Env:
//
//	PORT              listen port (default 8080; argv[1], when present, wins)
//	CP3_PG_HOST       PostgreSQL host (default 127.0.0.1)
//	CP3_PG_PORT       PostgreSQL port (default 5432)
//	CP3_PG_DB         PostgreSQL database (default helloworld)
//	CP3_PG_USER       PostgreSQL user (default postgres)
//	CP3_PG_PASSWORD   PostgreSQL password (default postgres)
//	CP3_REDIS_HOST    Redis host (default 127.0.0.1)
//	CP3_REDIS_PORT    Redis port (default 6379)
//
// Build: go build -o app .
// Run:   set PORT=8080 && set CP3_PG_HOST=127.0.0.1 ... (see above) && app
//
// Deviation: no external PostgreSQL driver is used (spec/constraint: stdlib
// only). Instead this file implements a minimal PostgreSQL wire-protocol
// client over net.Conn supporting trust (AuthenticationOk) and cleartext
// password authentication only — no MD5, SCRAM, or TLS. Connections are
// pooled (max worker count, see pgPool below) and the queries for one HTTP request
// run sequentially on its single checkout. Redis is reached with a minimal
// inline-command RESP client (GET/SET only).
package main

import (
	"bufio"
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
	if err := writeMessage(c.conn, 'Q', append([]byte(sql), 0)); err != nil {
		return nil, err
	}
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

// ---- minimal Redis client (inline commands, exclusive checkout) --------------
//
// Just enough RESP over net.Conn for /cached-queries:
//
//	GET world:<id>      -> "$<len>\r\n<data>\r\n" or "$-1\r\n" (nil)
//	SET world:<id> <n>  -> "+OK\r\n" (simple string)
//
// All failures set broken and behave as a cache miss (never propagate).

type redisClient struct {
	conn   net.Conn
	r      *bufio.Reader
	broken bool
}

// Borrow exclusively. A slow request holds no pool lock.
var idleRedis = make(chan *redisClient, connectionLimit())

func takeRedis() *redisClient {
	select {
	case client := <-idleRedis:
		return client
	default:
		client, _ := connectRedis()
		return client
	}
}

func connectRedis() (*redisClient, error) {
	addr := net.JoinHostPort(envOr("CP3_REDIS_HOST", "127.0.0.1"),
		envOr("CP3_REDIS_PORT", "6379"))
	conn, err := net.DialTimeout("tcp", addr, 5*time.Second)
	if err != nil {
		return nil, err
	}
	return &redisClient{conn: conn, r: bufio.NewReader(conn)}, nil
}

func (rc *redisClient) close() {
	rc.broken = true
	_ = rc.conn.Close()
}

// get returns the cached integer for key and whether it was a hit.
func (rc *redisClient) get(key string) (int, bool) {
	if rc.broken {
		return 0, false
	}
	if _, err := io.WriteString(rc.conn, "GET "+key+"\r\n"); err != nil {
		rc.broken = true
		return 0, false
	}
	line, err := rc.r.ReadString('\n')
	if err != nil {
		rc.broken = true
		return 0, false
	}
	line = strings.TrimRight(line, "\r\n")
	if line == "$-1" {
		return 0, false
	}
	if !strings.HasPrefix(line, "$") {
		rc.broken = true
		return 0, false
	}
	n, err := strconv.Atoi(line[1:])
	if err != nil || n < 0 {
		rc.broken = true
		return 0, false
	}
	buf := make([]byte, n+2)
	if _, err := io.ReadFull(rc.r, buf); err != nil {
		rc.broken = true
		return 0, false
	}
	v, err := strconv.Atoi(string(buf[:n]))
	if err != nil {
		return 0, false
	}
	return v, true
}

func (rc *redisClient) set(key string, value int) {
	if rc.broken {
		return
	}
	if _, err := io.WriteString(rc.conn,
		fmt.Sprintf("SET %s %d\r\n", key, value)); err != nil {
		rc.broken = true
		return
	}
	if _, err := rc.r.ReadString('\n'); err != nil { // consume "+OK"
		rc.broken = true
	}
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

func worldJSON(id, randomNumber int) string {
	return fmt.Sprintf(`{"id":%d,"randomNumber":%d}`, id, randomNumber)
}

// ---- handlers ------------------------------------------------------------

type server struct {
	pool *pgPool
}

func (s *server) cachedQueries(w http.ResponseWriter, r *http.Request) {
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

	rc := takeRedis()
	if rc != nil {
		_ = rc.conn.SetDeadline(time.Now().Add(5 * time.Second))
	}
	defer func() {
		if rc == nil {
			return
		}
		select {
		case idleRedis <- rc:
		default:
			rc.close()
		}
	}()

	var b strings.Builder
	b.WriteByte('[')
	for i := 0; i < n; i++ {
		id := randomID()
		randomNumber := 0
		hit := false
		if rc != nil {
			if v, found := rc.get(fmt.Sprintf("world:%d", id)); found {
				randomNumber = v
				hit = true
			}
			if rc.broken {
				rc.close()
				rc = nil
			}
		}
		if !hit {
			rows, err := client.query(fmt.Sprintf(
				"SELECT randomnumber FROM world WHERE id=%d", id))
			if err != nil {
				internalError(w, err)
				return
			}
			if len(rows) == 0 || len(rows[0]) < 1 {
				internalError(w, fmt.Errorf("no world row for id %d", id))
				return
			}
			v, err := strconv.Atoi(rows[0][0])
			if err != nil {
				internalError(w, err)
				return
			}
			randomNumber = v
			if rc != nil {
				rc.set(fmt.Sprintf("world:%d", id), randomNumber)
				if rc.broken {
					rc.close()
					rc = nil
				}
			}
		}
		if i > 0 {
			b.WriteByte(',')
		}
		b.WriteString(worldJSON(id, randomNumber))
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
	mux.HandleFunc("GET /cached-queries", s.cachedQueries)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(http.ListenAndServe(addr, mux))
}
