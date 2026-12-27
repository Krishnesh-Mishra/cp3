// TechEmpower FrameworkBenchmarks entry (PostgreSQL, Go, Gin + pgxpool variant).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/cached-queries?queries=N -> like /queries, but each randomNumber comes from
//	                           Redis (key "world:<id>") when cached, falling back
//	                           to PostgreSQL on a miss (then populating the cache);
//	                           Redis errors are treated as misses (N clamped 1..500).
//	Anything else            -> 404.
//
// Pooling: PostgreSQL uses the pgxpool pool (max worker count connections). Redis reuses up to the worker count.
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
// Run:   app <port>   (argv[1] > PORT env > 8080; CP3_PG_* as above)
//
// Deviation: this is the Gin + pgxpool variant of the Go entry (real
// PostgreSQL driver pooled connections via github.com/jackc/pgx/v5/pgxpool,
// instead of the stdlib entry's hand-written wire-protocol client). The
// stdlib entry remains in ../ (go/).
package main

import (
	"bufio"
	"context"
	"fmt"
	"io"
	"log"
	"math/rand/v2"
	"net"
	"os"
	"runtime"
	"strconv"
	"strings"
	"time"

	"github.com/gin-gonic/gin"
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
var redisSlots = make(chan struct{}, connectionLimit())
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

// ---- handlers ------------------------------------------------------------

type server struct {
	pool *pgxpool.Pool
}

func (s *server) cachedQueries(c *gin.Context) {
	n := clampQueries(c)
	ctx := c.Request.Context()

	redisSlots <- struct{}{}
	defer func() { <-redisSlots }()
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

	worlds := make([]world, 0, n)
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
			w, err := fetchWorld(ctx, s.pool, id)
			if err != nil {
				internalError(c, err)
				return
			}
			randomNumber = w.RandomNumber
			if rc != nil {
				rc.set(fmt.Sprintf("world:%d", id), randomNumber)
				if rc.broken {
					rc.close()
					rc = nil
				}
			}
		}
		worlds = append(worlds, world{ID: id, RandomNumber: randomNumber})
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
	r.GET("/cached-queries", s.cachedQueries)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(r.Run(addr))
}
