// latency-rss (go entry) -- net/http only, no external packages.
//
// Build:  go build -o latency-rss-go.exe .
// Run:    latency-rss-go.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One handler serves every request on its own
// goroutine; net/http keeps HTTP/1.1 connections alive between requests.
//
// Allocation discipline (this benchmark measures steady-state RSS over a
// long soak): the three bodies are package-level byte slices reused for
// every request -- the handler writes them verbatim and retains nothing
// per request. Content-Length is set explicitly from constants, so
// responses are never chunked. The server's error log is discarded so a
// soak prints nothing and accumulates nothing.

package main

import (
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"strconv"
)

var (
	bodyOK       = []byte("ok")
	bodyRoot     = []byte("health-server ok")
	bodyNotFound = []byte("not found")
)

func writePlain(w http.ResponseWriter, status int, body []byte) {
	w.Header().Set("Content-Type", "text/plain")
	w.Header().Set("Content-Length", strconv.Itoa(len(body)))
	w.WriteHeader(status)
	_, _ = w.Write(body)
}

func handler(w http.ResponseWriter, r *http.Request) {
	// r.RequestURI is the raw request-target exactly as sent, so a query
	// string ("/healthz?x=1") does not match -- identical to the other
	// entries, which compare the raw target.
	switch {
	case r.Method == http.MethodGet && r.RequestURI == "/healthz":
		writePlain(w, http.StatusOK, bodyOK)
	case r.Method == http.MethodGet && r.RequestURI == "/":
		writePlain(w, http.StatusOK, bodyRoot)
	default:
		writePlain(w, http.StatusNotFound, bodyNotFound)
	}
}

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}

	address := fmt.Sprintf("127.0.0.1:%d", port)
	server := &http.Server{
		Addr:     address,
		Handler:  http.HandlerFunc(handler),
		ErrorLog: log.New(io.Discard, "", 0),
	}
	fmt.Printf("listening on http://%s\n", address)
	if err := server.ListenAndServe(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
