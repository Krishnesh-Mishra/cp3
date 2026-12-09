// websocket-echo (go entry) -- standard library only, hand-rolled RFC 6455.
//
// Run:   go run main.go [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
//   GET /ws with Upgrade: websocket + Sec-WebSocket-Key
//       -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
//          Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One goroutine per connection. Frame handling: parse
// FIN/opcode/payload-len (7-bit, 16-bit, 64-bit forms), read the masking key
// when masked and unmask, accumulate fragmented messages until FIN, echo one
// unmasked frame with the same opcode/payload (minimal length encoding),
// ping -> pong with same payload, close -> close with same payload then close.
// SHA-1 and base64 here are the stdlib primitives (crypto/sha1,
// encoding/base64); the handshake/framing itself is hand-written.
package main

import (
	"bufio"
	"crypto/sha1"
	"encoding/base64"
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"os"
	"strconv"
	"strings"
)

const guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

const (
	opCont   = 0x0
	opText   = 0x1
	opBinary = 0x2
	opClose  = 0x8
	opPing   = 0x9
	opPong   = 0xA
)

func computeAccept(key string) string {
	sum := sha1.Sum([]byte(key + guid))
	return base64.StdEncoding.EncodeToString(sum[:])
}

func sendFrame(w io.Writer, opcode byte, payload []byte) error {
	head := []byte{0x80 | opcode}
	switch n := len(payload); {
	case n < 126:
		head = append(head, byte(n))
	case n < 65536:
		head = append(head, 126, byte(n>>8), byte(n))
	default:
		head = append(head, 127)
		var ext [8]byte
		binary.BigEndian.PutUint64(ext[:], uint64(n))
		head = append(head, ext[:]...)
	}
	if _, err := w.Write(head); err != nil {
		return err
	}
	_, err := w.Write(payload)
	return err
}

func readExact(r *bufio.Reader, n int) ([]byte, error) {
	buf := make([]byte, n)
	_, err := io.ReadFull(r, buf)
	return buf, err
}

func echoLoop(conn net.Conn, r *bufio.Reader) {
	var fragOpcode byte
	var fragPayload []byte
	fragmenting := false
	for {
		head, err := readExact(r, 2)
		if err != nil {
			return
		}
		fin := head[0]&0x80 != 0
		opcode := head[0] & 0x0F
		masked := head[1]&0x80 != 0
		length := uint64(head[1] & 0x7F)
		if length == 126 {
			ext, err := readExact(r, 2)
			if err != nil {
				return
			}
			length = uint64(binary.BigEndian.Uint16(ext))
		} else if length == 127 {
			ext, err := readExact(r, 8)
			if err != nil {
				return
			}
			length = binary.BigEndian.Uint64(ext)
		}
		var key []byte
		if masked {
			if key, err = readExact(r, 4); err != nil {
				return
			}
		}
		payload, err := readExact(r, int(length))
		if err != nil {
			return
		}
		if masked {
			for i := range payload {
				payload[i] ^= key[i%4]
			}
		}

		switch opcode {
		case opClose:
			_ = sendFrame(conn, opClose, payload)
			return
		case opPing:
			if err := sendFrame(conn, opPong, payload); err != nil {
				return
			}
			continue
		case opPong:
			continue
		case opCont:
			fragPayload = append(fragPayload, payload...)
			if !fin {
				continue
			}
			opcode = fragOpcode
			payload = fragPayload
			fragmenting = false
			fragPayload = nil
		case opText, opBinary:
			if !fin {
				fragOpcode = opcode
				fragPayload = append(fragPayload[:0], payload...)
				fragmenting = true
				continue
			}
		default:
			return
		}
		_ = fragmenting
		if err := sendFrame(conn, opcode, payload); err != nil {
			return
		}
	}
}

func respond(conn net.Conn, status int, reason, body string) {
	fmt.Fprintf(conn, "HTTP/1.1 %d %s\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
		status, reason, len(body), body)
}

func handle(conn net.Conn) {
	defer conn.Close()
	r := bufio.NewReader(conn)

	// Request head lines until the blank line; the same buffered reader then
	// carries any leftover bytes into the frame loop.
	var lines []string
	for {
		line, err := r.ReadString('\n')
		if err != nil {
			return
		}
		line = strings.TrimRight(line, "\r\n")
		if line == "" {
			break
		}
		lines = append(lines, line)
		if len(lines) > 200 {
			return
		}
	}
	if len(lines) == 0 {
		return
	}
	parts := strings.SplitN(lines[0], " ", 3)
	method, path := "", ""
	if len(parts) > 0 {
		method = parts[0]
	}
	if len(parts) > 1 {
		path = parts[1]
	}
	headers := map[string]string{}
	for _, line := range lines[1:] {
		if i := strings.Index(line, ":"); i >= 0 {
			headers[strings.ToLower(strings.TrimSpace(line[:i]))] = strings.TrimSpace(line[i+1:])
		}
	}

	key, hasKey := headers["sec-websocket-key"]
	isWS := method == "GET" && path == "/ws" &&
		strings.EqualFold(headers["upgrade"], "websocket") && hasKey

	switch {
	case method == "GET" && path == "/healthz" && !isWS:
		respond(conn, 200, "OK", "ok")
	case isWS:
		fmt.Fprintf(conn, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
			computeAccept(key))
		echoLoop(conn, r)
	default:
		respond(conn, 404, "Not Found", "not found")
	}
}

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if p, err := strconv.Atoi(os.Args[1]); err == nil {
			port = p
		}
	}
	listener, err := net.Listen("tcp", "127.0.0.1:"+strconv.Itoa(port))
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	fmt.Printf("listening on http://127.0.0.1:%d\n", port)
	for {
		conn, err := listener.Accept()
		if err != nil {
			continue
		}
		go handle(conn)
	}
}
