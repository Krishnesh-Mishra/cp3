package main

import (
	"fmt"
	"log"
	"net"
	"net/http"
	"os"
	"strconv"
	"time"
)

func main() {
	if len(os.Args) != 2 {
		log.Fatal("expected one local port")
	}
	port, err := strconv.ParseUint(os.Args[1], 10, 16)
	if err != nil || port == 0 {
		log.Fatal("invalid local port")
	}
	listener, err := net.Listen("tcp4", fmt.Sprintf("127.0.0.1:%d", port))
	if err != nil {
		log.Fatal(err)
	}
	server := http.Server{ReadHeaderTimeout: 4 * time.Second, Handler: http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		code, text := 404, "not found"
		if r.Method == http.MethodGet && r.URL.Path == "/healthz" {
			code, text = 200, "ok"
		}
		if r.Method == http.MethodGet && r.URL.Path == "/plaintext" {
			code, text = 200, "hello, world!"
		}
		w.Header().Set("Content-Type", "text/plain; charset=utf-8")
		w.Header().Set("Content-Length", strconv.Itoa(len(text)))
		w.WriteHeader(code)
		fmt.Fprint(w, text)
	})}
	fmt.Printf("READY %d\n", port)
	log.Fatal(server.Serve(listener))
}
