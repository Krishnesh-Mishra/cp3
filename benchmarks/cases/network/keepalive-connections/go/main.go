// keepalive-connections (go entry) -- net/http only, standard library.
//
// Build:  go build -o keepalive-connections.exe main.go
// Run:    keepalive-connections.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. net/http serves every connection on its own
// goroutine and loops over sequential keep-alive requests until the
// client closes. The shared atomic counter is driven by
// http.Server.ConnState: StateNew increments, StateClosed decrements;
// a /count response therefore includes its own connection.

package main

import (
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"strconv"
	"sync/atomic"
)

var openConnections atomic.Int64

func handler(w http.ResponseWriter, r *http.Request) {
	// Consume any request body so the connection can serve the next
	// sequential request cleanly.
	_, _ = io.Copy(io.Discard, r.Body)

	status := http.StatusNotFound
	body := "not found"
	if r.Method == http.MethodGet && r.URL.Path == "/healthz" {
		status = http.StatusOK
		body = "ok"
	} else if r.Method == http.MethodGet && r.URL.Path == "/count" {
		status = http.StatusOK
		body = strconv.FormatInt(openConnections.Load(), 10)
	}

	w.Header().Set("Content-Type", "text/plain")
	w.Header().Set("Content-Length", strconv.Itoa(len(body)))
	w.WriteHeader(status)
	_, _ = io.WriteString(w, body)
}

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}

	address := fmt.Sprintf("127.0.0.1:%d", port)
	listener, err := net.Listen("tcp", address)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}

	server := &http.Server{
		Addr:    address,
		Handler: http.HandlerFunc(handler),
		ConnState: func(_ net.Conn, state http.ConnState) {
			switch state {
			case http.StateNew:
				openConnections.Add(1)
			case http.StateClosed:
				openConnections.Add(-1)
			}
		},
	}

	fmt.Printf("listening on http://%s\n", address)
	if err := server.Serve(listener); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
