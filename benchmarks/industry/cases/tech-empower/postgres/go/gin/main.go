// TechEmpower FrameworkBenchmarks entry (PostgreSQL, Go, Gin + pgxpool variant).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/db                   -> one random world row as JSON
//	/queries?queries=N    -> N random world rows as a JSON array (N clamped 1..500)
//	/fortunes             -> all fortunes (+1 added) sorted by message, HTML table
//	/updates?queries=N    -> N random world rows updated with new random numbers, JSON array
//
// Pooling: PostgreSQL uses the pgxpool pool (max worker count connections).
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
// Run:   app <port>   (argv[1] > PORT env > 8080; CP3_PG_* as above)
//
// Deviation: this is the Gin + pgxpool variant of the Go entry (real
// PostgreSQL driver pooled connections via github.com/jackc/pgx/v5/pgxpool,
// instead of the stdlib entry's hand-written wire-protocol client). The
// stdlib entry remains in ../ (go/).
package main

import (
	"context"
	"fmt"
	"log"
	"math/rand/v2"
	"net"
	"os"
	"runtime"
	"sort"
	"strconv"
	"strings"

	"github.com/gin-gonic/gin"
	"github.com/jackc/pgx/v5/pgconn"
	"github.com/jackc/pgx/v5/pgxpool"
)

// ---- configuration -------------------------------------------------------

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

// newPool builds a pgx connection pool from the CP3_PG_* environment.
// Field assignment on ConnConfig avoids conn-string quoting bugs (spaces or
// special characters in the password); TLSConfig=nil is the sslmode=disable
// equivalent (the local container uses trust auth).
func newPool() *pgxpool.Pool {
	cfg, err := pgxpool.ParseConfig("")
	if err != nil {
		log.Fatalf("parse pg config: %v", err)
	}
	portStr := envOr("CP3_PG_PORT", "5432")
	port, err := strconv.Atoi(portStr)
	if err != nil || port < 0 || port > 65535 {
		log.Fatalf("invalid CP3_PG_PORT %q", portStr)
	}
	cfg.ConnConfig.Host = envOr("CP3_PG_HOST", "127.0.0.1")
	cfg.ConnConfig.Port = uint16(port)
	cfg.ConnConfig.Database = envOr("CP3_PG_DB", "helloworld")
	cfg.ConnConfig.User = envOr("CP3_PG_USER", "postgres")
	cfg.ConnConfig.Password = envOr("CP3_PG_PASSWORD", "postgres")
	cfg.ConnConfig.TLSConfig = nil // sslmode=disable
	cfg.MaxConns = int32(connectionLimit())

	pool, err := pgxpool.NewWithConfig(context.Background(), cfg)
	if err != nil {
		log.Fatalf("create pg pool: %v", err)
	}
	return pool
}

// ---- HTTP helpers --------------------------------------------------------

type world struct {
	ID           int `json:"id"`
	RandomNumber int `json:"randomNumber"`
}

// internalError responds 500 with an empty body; the server keeps serving.
func internalError(c *gin.Context, err error) {
	log.Printf("error: %v", err)
	c.Data(500, "text/plain", nil)
}

// clampQueries parses ?queries=N: missing/invalid/<1 => 1, >500 => 500.
func clampQueries(c *gin.Context) int {
	n, err := strconv.Atoi(c.Query("queries"))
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

// fetchWorld runs the SELECT for one id and returns its row.
func fetchWorld(ctx context.Context, pool *pgxpool.Pool, id int) (world, error) {
	var w world
	err := pool.QueryRow(ctx,
		"SELECT id, randomnumber FROM world WHERE id=$1", id).
		Scan(&w.ID, &w.RandomNumber)
	if err != nil {
		return world{}, err
	}
	return w, nil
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
	pool *pgxpool.Pool
}

func (s *server) db(c *gin.Context) {
	w, err := fetchWorld(c.Request.Context(), s.pool, randomID())
	if err != nil {
		internalError(c, err)
		return
	}
	c.Header("Content-Type", "application/json")
	c.JSON(200, w)
}

// One Sync per execution preserves autocommit and error boundaries.
func pipelineWorlds(ctx context.Context, pool *pgxpool.Pool, worlds []world, update bool) (err error) {
	conn, err := pool.Acquire(ctx)
	if err != nil {
		return err
	}
	defer conn.Release()
	pipe := conn.Conn().PgConn().StartPipeline(ctx)
	defer func() {
		if closeErr := pipe.Close(); err == nil {
			err = closeErr
		}
	}()
	for _, w := range worlds {
		id := []byte(strconv.Itoa(w.ID))
		if update {
			pipe.SendQueryParams("UPDATE world SET randomnumber=$1 WHERE id=$2",
				[][]byte{[]byte(strconv.Itoa(w.RandomNumber)), id}, nil, nil, nil)
		} else {
			pipe.SendQueryParams("SELECT id, randomnumber FROM world WHERE id=$1", [][]byte{id}, nil, nil, nil)
		}
		pipe.SendPipelineSync()
	}
	if err := pipe.Flush(); err != nil {
		return err
	}
	for i := range worlds {
		res, err := pipe.GetResults()
		if err != nil {
			return err
		}
		reader, ok := res.(*pgconn.ResultReader)
		if !ok {
			return fmt.Errorf("expected PostgreSQL result")
		}
		if !update {
			if !reader.NextRow() {
				return fmt.Errorf("missing World row")
			}
			fields := reader.Values()
			if len(fields) != 2 {
				return fmt.Errorf("invalid World row")
			}
			worlds[i].ID, err = strconv.Atoi(string(fields[0]))
			if err != nil {
				return err
			}
			worlds[i].RandomNumber, err = strconv.Atoi(string(fields[1]))
			if err != nil {
				return err
			}
		}
		if _, err := reader.Close(); err != nil {
			return err
		}
		sync, err := pipe.GetResults()
		if err != nil {
			return err
		}
		if _, ok := sync.(*pgconn.PipelineSync); !ok {
			return fmt.Errorf("missing PostgreSQL Sync")
		}
	}
	return nil
}

func (s *server) queries(c *gin.Context) {
	n := clampQueries(c)

	worlds := make([]world, n)
	for i := range worlds {
		worlds[i].ID = randomID()
	}
	if err := pipelineWorlds(c.Request.Context(), s.pool, worlds, false); err != nil {
		internalError(c, err)
		return
	}

	c.Header("Content-Type", "application/json")
	c.JSON(200, worlds)
}

type fortune struct {
	id      int
	message string
}

func (s *server) fortunes(c *gin.Context) {
	rows, err := s.pool.Query(c.Request.Context(), "SELECT id, message FROM fortune")
	if err != nil {
		internalError(c, err)
		return
	}
	defer rows.Close()

	fortunes := make([]fortune, 0, 13)
	for rows.Next() {
		var f fortune
		if err := rows.Scan(&f.id, &f.message); err != nil {
			internalError(c, err)
			return
		}
		fortunes = append(fortunes, f)
	}
	if err := rows.Err(); err != nil {
		internalError(c, err)
		return
	}
	fortunes = append(fortunes, fortune{
		id:      0,
		message: "Additional fortune added at request time.",
	})
	sort.Slice(fortunes, func(i, j int) bool {
		return fortunes[i].message < fortunes[j].message
	})

	var b strings.Builder
	b.WriteString("<!DOCTYPE html><html><head><title>Fortunes</title></head>" +
		"<body><table><tr><th>id</th><th>message</th></tr>")
	for _, f := range fortunes {
		fmt.Fprintf(&b, "<tr><td>%d</td><td>%s</td></tr>", f.id, escapeHTML(f.message))
	}
	b.WriteString("</table></body></html>")

	c.Header("Content-Type", "text/html; charset=utf-8")
	c.Data(200, "text/html; charset=utf-8", []byte(b.String()))
}

func (s *server) updates(c *gin.Context) {
	n := clampQueries(c)
	worlds := make([]world, n)
	for i := range worlds {
		worlds[i].ID = randomID()
	}
	if err := pipelineWorlds(c.Request.Context(), s.pool, worlds, false); err != nil {
		internalError(c, err)
		return
	}
	for i := range worlds {
		worlds[i].RandomNumber = rand.IntN(10000) + 1
	}
	if err := pipelineWorlds(c.Request.Context(), s.pool, worlds, true); err != nil {
		internalError(c, err)
		return
	}

	c.Header("Content-Type", "application/json")
	c.JSON(200, worlds)
}

// ---- main ----------------------------------------------------------------

func main() {
	gin.SetMode(gin.ReleaseMode)

	s := &server{pool: newPool()}
	defer s.pool.Close()

	r := gin.New()
	r.Use(gin.Recovery())
	r.GET("/db", s.db)
	r.GET("/queries", s.queries)
	r.GET("/fortunes", s.fortunes)
	r.GET("/updates", s.updates)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(r.Run(addr))
}
