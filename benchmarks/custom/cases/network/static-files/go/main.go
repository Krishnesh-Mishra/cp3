// static-files (go entry) -- standard library only (net/http). The file
// table is generated in memory at startup (the documented adaptation:
// generated content instead of disk files, so every language serves
// byte-identical bodies).
//
// Build:  go build -o static-files.exe main.go
// Run:    static-files.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz          -> 200 text/plain "ok"
//   GET /static/hello.txt -> 200 text/plain "hello from static\n" (18 bytes)
//   GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
//                            b[i] = (i * 31 + 7) % 256 for i in 0..65535
//   anything else (unknown path, unknown /static/ name, any path containing
//   "..", non-GET methods) -> 404 text/plain "not found". No directory
//   listing.
//
// Binds 127.0.0.1 only. A plain HandlerFunc (no ServeMux) is used so no
// path cleaning/redirect ever rewrites the request path before routing: a
// path containing ".." reaches the handler as-is and is a 404 here.
package main

import (
	"fmt"
	"io"
	"net/http"
	"os"
	"strconv"
	"strings"
)

// In-memory file table, built identically in every entry.
var hello = []byte("hello from static\n")

var dataBin = func() []byte {
	data := make([]byte, 65536)
	for i := range data {
		data[i] = byte((i*31 + 7) % 256)
	}
	return data
}()

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}

	handler := http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		// Consume any request body so a following request on this
		// keep-alive connection parses cleanly.
		_, _ = io.Copy(io.Discard, r.Body)

		status := http.StatusNotFound
		contentType := "text/plain"
		body := []byte("not found")
		path := r.URL.Path
		if !strings.Contains(path, "..") {
			switch {
			case r.Method == http.MethodGet && path == "/healthz":
				status, body = http.StatusOK, []byte("ok")
			case r.Method == http.MethodGet && path == "/static/hello.txt":
				status, body = http.StatusOK, hello
			case r.Method == http.MethodGet && path == "/static/data.bin":
				status, contentType, body = http.StatusOK, "application/octet-stream", dataBin
			}
		}

		header := w.Header()
		header.Set("Content-Type", contentType)
		header.Set("Content-Length", strconv.Itoa(len(body)))
		w.WriteHeader(status)
		_, _ = w.Write(body)
	})

	address := fmt.Sprintf("127.0.0.1:%d", port)
	server := &http.Server{Addr: address, Handler: handler}
	fmt.Printf("listening on http://%s\n", address)
	if err := server.ListenAndServe(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
