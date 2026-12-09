// large-response (go entry) -- standard library only (net/http).
//
// Build:  go build -o large-response.exe main.go
// Run:    large-response.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The 1 MiB body is generated once at startup.
package main

import (
	"fmt"
	"net/http"
	"os"
	"strconv"
)

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}

	body := make([]byte, 1048576)
	for i := range body {
		body[i] = byte((i*31 + 7) % 256)
	}

	handler := http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch {
		case r.Method == http.MethodGet && r.URL.Path == "/healthz":
			w.Header().Set("Content-Type", "text/plain")
			w.Header().Set("Content-Length", "2")
			w.WriteHeader(http.StatusOK)
			w.Write([]byte("ok"))
		case r.Method == http.MethodGet && r.URL.Path == "/big":
			w.Header().Set("Content-Type", "application/octet-stream")
			w.Header().Set("Content-Length", strconv.Itoa(len(body)))
			w.WriteHeader(http.StatusOK)
			w.Write(body)
		default:
			w.Header().Set("Content-Type", "text/plain")
			w.Header().Set("Content-Length", "9")
			w.WriteHeader(http.StatusNotFound)
			w.Write([]byte("not found"))
		}
	})

	address := fmt.Sprintf("127.0.0.1:%d", port)
	fmt.Printf("listening on http://%s\n", address)
	if err := http.ListenAndServe(address, handler); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
