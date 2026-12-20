// The keep-alive workload requires an exact cohort of independent sockets
// that remain open while a separate connection requests /count.
package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"strconv"
	"strings"
	"time"
)

type result struct {
	Requests int     `json:"requests"`
	Errors   int     `json:"errors"`
	Count    int     `json:"count"`
	Elapsed  float64 `json:"elapsed_ms"`
	Failure  string  `json:"failure,omitempty"`
}

func request(conn net.Conn, path string) error {
	_, err := fmt.Fprintf(conn, "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", path)
	return err
}

func read(conn net.Conn, deadline time.Time) (string, error) {
	conn.SetReadDeadline(deadline)
	res, err := http.ReadResponse(bufio.NewReader(conn), nil)
	if err != nil {
		return "", err
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK {
		return "", fmt.Errorf("HTTP %d", res.StatusCode)
	}
	body, err := io.ReadAll(io.LimitReader(res.Body, 64))
	return string(body), err
}

func run(address string, count int) result {
	start := time.Now()
	sockets := make([]net.Conn, 0, count)
	defer func() {
		for _, conn := range sockets {
			conn.Close()
		}
	}()
	var out result
	dialer := net.Dialer{Timeout: 5 * time.Second}
	for len(sockets) < count {
		conn, err := dialer.Dial("tcp4", address)
		if err == nil {
			conn.SetWriteDeadline(time.Now().Add(5 * time.Second))
			err = request(conn, "/healthz")
		}
		if err != nil {
			if conn != nil {
				conn.Close()
			}
			out.Failure = fmt.Sprintf("opened %d/%d sockets: %v", len(sockets), count, err)
			break
		}
		sockets = append(sockets, conn)
	}

	client := http.Client{Timeout: 10 * time.Second}
	defer client.CloseIdleConnections()
	res, err := client.Get("http://" + address + "/count")
	if err == nil {
		body, readErr := io.ReadAll(io.LimitReader(res.Body, 64))
		res.Body.Close()
		if readErr == nil && res.StatusCode == 200 {
			out.Count, err = strconv.Atoi(strings.TrimSpace(string(body)))
		} else {
			err = fmt.Errorf("HTTP %d: %v", res.StatusCode, readErr)
		}
	}
	if out.Failure == "" && (err != nil || out.Count != count+1) {
		out.Failure = fmt.Sprintf("server reported %d open sockets, wanted %d (%v)", out.Count, count+1, err)
	}

	deadline := time.Now().Add(20 * time.Second)
	for _, conn := range sockets {
		if body, err := read(conn, deadline); err == nil && body == "ok" {
			out.Requests++
		}
	}
	out.Errors = count - out.Requests
	out.Elapsed = float64(time.Since(start)) / float64(time.Millisecond)
	return out
}

func main() {
	if len(os.Args) != 3 {
		fmt.Fprintln(os.Stderr, "usage: keepalive-load PORT COUNT")
		os.Exit(2)
	}
	count, err := strconv.Atoi(os.Args[2])
	if err != nil || count < 1 {
		fmt.Fprintln(os.Stderr, "connection count must be positive")
		os.Exit(2)
	}
	json.NewEncoder(os.Stdout).Encode(run("127.0.0.1:"+os.Args[1], count))
}
