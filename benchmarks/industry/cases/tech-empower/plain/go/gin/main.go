// TechEmpower FrameworkBenchmarks entry (Plain, Go, Gin variant).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/plaintext            -> text/plain "Hello, World!"
//	/json                 -> application/json {"message":"Hello, World!"}
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis), so the
// pgxpool pool from the database-backed sibling is gone. The stdlib entry
// remains in ../ (go/).
//
// Env:
//
//	PORT              listen port (default 8080; argv[1], when present, wins)
//
// Build: go build -o app .
// Run:   app <port>
package main

import (
	"log"
	"net"
	"os"

	"github.com/gin-gonic/gin"
)

// ---- configuration -------------------------------------------------------

func envOr(key, def string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return def
}

// ---- handlers ------------------------------------------------------------

type message struct {
	Message string `json:"message"`
}

func plaintext(c *gin.Context) {
	c.Header("Content-Type", "text/plain")
	c.Data(200, "text/plain", []byte("Hello, World!"))
}

func json(c *gin.Context) {
	c.Header("Content-Type", "application/json")
	c.JSON(200, message{Message: "Hello, World!"})
}

// ---- main ----------------------------------------------------------------

func main() {
	gin.SetMode(gin.ReleaseMode)

	r := gin.New()
	r.Use(gin.Recovery())
	r.GET("/plaintext", plaintext)
	r.GET("/json", json)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(r.Run(addr))
}
