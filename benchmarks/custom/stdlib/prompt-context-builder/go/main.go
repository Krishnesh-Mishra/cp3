// prompt-context-builder (go entry) -- simulated chat prompt context:
// an 8192-character system string, a sliding window of at most 400 messages
// (oldest evicted by reslicing the window slice), and every 25 steps a
// hand-written serialization of the whole context built from a parts slice
// plus strings.Join. The escape rule is backslash -> "\\" first, then
// quote -> "\"; no JSON library is used for serialization. Same workload
// and output as every other entry (see the case README).
//
// Build:  go build -o prompt-context-builder.exe main.go
// Run:    prompt-context-builder.exe

package main

import (
	"fmt"
	"strings"
)

const SYSTEM_LEN = 8192
const WINDOW = 400
const STEPS = 30000
const MOD = 1000000007

func escapeText(s string) string {
	return strings.ReplaceAll(strings.ReplaceAll(s, "\\", "\\\\"), "\"", "\\\"")
}

func buildSystem() string {
	parts := make([]string, 0, SYSTEM_LEN)
	for i := 0; i < SYSTEM_LEN; i++ {
		parts = append(parts, string(rune(32+((i*31)%95))))
	}
	return strings.Join(parts, "")
}

func main() {
	system := buildSystem()
	var window []string
	var total int64
	for s := int64(0); s < STEPS; s++ {
		start := (s * 7919) % (SYSTEM_LEN - 512)
		toolLen := int64(128 + (s % 128))
		toolParts := make([]string, 0, toolLen)
		for j := int64(0); j < toolLen; j++ {
			toolParts = append(toolParts, string(rune(32+(((s*131+j*17)%95)))))
		}
		message := system[start:start+512] + "|" + strings.Join(toolParts, "")
		window = append(window, message)
		if int64(len(window)) > WINDOW {
			window = window[1:]
		}
		if s%25 == 24 {
			parts := make([]string, 0, len(window)*3+4)
			parts = append(parts, "{\"system\":\"")
			parts = append(parts, escapeText(system))
			parts = append(parts, "\",\"messages\":[")
			for idx, m := range window {
				if idx > 0 {
					parts = append(parts, ",")
				}
				parts = append(parts, "\"")
				parts = append(parts, escapeText(m))
				parts = append(parts, "\"")
			}
			parts = append(parts, "]}")
			text := strings.Join(parts, "")
			total = (total + int64(len(text))*31 + int64(text[0]) + int64(text[len(text)-1])) % MOD
		}
	}
	fmt.Println(total)
}
