// json-stream-incremental (go entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, parse that single
// record with encoding/json, and fold its fields.
//
// Build: go build -o json-stream-incremental.exe main.go
// Run:   json-stream-incremental.exe
//
// Expected output: 647211,120000 (see the task README). The scanner state
// transitions are the shared pseudocode in the README; only the single-record
// field extraction uses a stdlib JSON parser.
package main

import (
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
)

const (
	records = 120000
	frag    = 64
	mod     = 1000003
)

type rec struct {
	ID    int      `json:"id"`
	Score int      `json:"score"`
	Name  string   `json:"name"`
	Tags  []string `json:"tags"`
}

func buildText() []byte {
	var b strings.Builder
	b.Grow(7900000)
	b.WriteByte('[')
	for n := 0; n < records; n++ {
		if n > 0 {
			b.WriteByte(',')
		}
		b.WriteString(`{"id":`)
		b.WriteString(strconv.Itoa(n))
		b.WriteString(`,"score":`)
		b.WriteString(strconv.Itoa((n * 29) % 100000))
		b.WriteString(`,"name":"item-`)
		b.WriteString(strconv.Itoa(n))
		b.WriteString(`","tags":["a","bb"]}`)
	}
	b.WriteByte(']')
	return []byte(b.String())
}

func main() {
	text := buildText()

	depth := 0
	inStr := false
	esc := false
	inRec := false
	var recBuf []byte
	var h int64
	var count int64

	for off := 0; off < len(text); off += frag {
		end := off + frag
		if end > len(text) {
			end = len(text)
		}
		for _, c := range text[off:end] {
			if inRec {
				recBuf = append(recBuf, c)
			}
			if inStr {
				if esc {
					esc = false
				} else if c == '\\' {
					esc = true
				} else if c == '"' {
					inStr = false
				}
			} else {
				if c == '"' {
					inStr = true
					esc = false
				} else if c == '{' {
					if depth == 1 && !inRec {
						inRec = true
						recBuf = append(recBuf[:0], c)
					}
					depth++
				} else if c == '[' {
					depth++
				} else if c == '}' {
					depth--
					if inRec && depth == 1 {
						var r rec
						if err := json.Unmarshal(recBuf, &r); err != nil {
							panic(err)
						}
						var tagSum int64
						for _, tag := range r.Tags {
							tagSum += int64(len(tag))
						}
						h = (h*31 + int64(r.ID) + int64(r.Score) + int64(len(r.Name)) + tagSum) % mod
						count++
						inRec = false
						recBuf = recBuf[:0]
					}
				} else if c == ']' {
					depth--
				}
			}
		}
	}

	fmt.Printf("%d,%d\n", h, count)
}
