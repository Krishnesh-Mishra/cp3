// TechEmpower FrameworkBenchmarks entry (Plain, Go, stdlib only).
//
// Routes (all GET, bound to 127.0.0.1:$PORT):
//
//	/plaintext            -> text/plain "Hello, World!"
//	/json                 -> application/json {"message":"Hello, World!"}
//
// Anything else -> 404 (stdlib ServeMux default); a non-GET method on a
// known path -> 405.
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis). The
// database-backed siblings live in ../postgres/ and ../cache/ flavours
// of this case.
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
	"net/http"
	"os"
)

// ---- configuration -------------------------------------------------------

func envOr(key, def string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return def
}

// ---- handlers ------------------------------------------------------------

func plaintext(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Content-Type", "text/plain")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte("Hello, World!"))
}

func json(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(`{"message":"Hello, World!"}`))
}

// ---- main ----------------------------------------------------------------

func main() {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /plaintext", plaintext)
	mux.HandleFunc("GET /json", json)

	port := envOr("PORT", "8080")
	if len(os.Args) > 1 && os.Args[1] != "" {
		port = os.Args[1]
	}
	addr := net.JoinHostPort("127.0.0.1", port)
	log.Printf("listening on %s", addr)
	log.Fatal(http.ListenAndServe(addr, mux))
}
