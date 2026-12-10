// sse-stream-parser (go entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, parse each `data:` JSON
// payload with encoding/json, and fold id+score.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer ([]byte, Go's mutable byte string) + start offset; append
// chunk; repeatedly find "\n\n" from start; parse the data: payload;
// h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: copy the unprocessed tail to
// the front (buffer=buffer[start:]), start=0.
// At the end, flush any remaining non-empty event.
//
// Build:  go build -o sse-stream-parser.exe main.go
// Run:    sse-stream-parser.exe
//
// Expected output (two lines):
// 300000
// 150657

package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
)

const (
	events    = 300000
	mod       = 1000003
	compactAt = 65536
)

type Ev struct {
	ID    int64  `json:"id"`
	V     string `json:"v"`
	Score int64  `json:"score"`
}

func buildText() string {
	var b strings.Builder
	for n := 0; n < events; n++ {
		score := (n * 37) % 100000
		b.WriteString("id: ")
		b.WriteString(strconv.Itoa(n))
		b.WriteString("\ndata: {\"id\":")
		b.WriteString(strconv.Itoa(n))
		b.WriteString(",\"v\":\"t")
		b.WriteString(strconv.Itoa(n % 1000))
		b.WriteString("\",\"score\":")
		b.WriteString(strconv.Itoa(score))
		b.WriteString("}\n\n")
	}
	return b.String()
}

func main() {
	text := buildText()
	textLen := len(text)

	var h int64
	var count int64
	// The parser buffer is a []byte: Go's mutable byte string, the analogue
	// of Rust's String / C++'s std::string / Java's StringBuilder in the
	// other entries. append is amortized, and compaction below copies the
	// unprocessed tail to the front -- the same buffer/start/find/compaction
	// algorithm as every other entry. (An immutable string `buf += chunk`
	// would copy the whole buffer on every chunk.)
	buf := []byte{}
	sep := []byte("\n\n")
	dataPrefix := []byte("data: ")
	start := 0
	pos := 0
	var state uint32 = 12345

	for pos < textLen {
		state = state*1664525 + 1013904223
		size := 1 + int(state%113)
		if pos+size > textLen {
			size = textLen - pos
		}
		buf = append(buf, text[pos:pos+size]...)
		pos += size

		for {
			rel := bytes.Index(buf[start:], sep)
			if rel < 0 {
				break
			}
			idx := start + rel
			event := buf[start:idx]
			d := bytes.Index(event, dataPrefix)
			payload := event[d+6:]
			var ev Ev
			if err := json.Unmarshal(payload, &ev); err != nil {
				panic(err)
			}
			h = (h*31 + ev.ID + ev.Score) % mod
			count++
			start = idx + 2
		}

		if start > compactAt {
			buf = append(buf[:0], buf[start:]...)
			start = 0
		}
	}

	if start < len(buf) {
		event := buf[start:]
		d := bytes.Index(event, dataPrefix)
		payload := event[d+6:]
		var ev Ev
		if err := json.Unmarshal(payload, &ev); err != nil {
			panic(err)
		}
		h = (h*31 + ev.ID + ev.Score) % mod
		count++
	}

	fmt.Println(count)
	fmt.Println(h)
}
