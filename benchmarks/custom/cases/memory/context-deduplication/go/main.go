// context-deduplication (go entry) -- 4,000 conversations all assigning the
// one 64 KiB PROMPT string; every 100th is mutated to PROMPT+"|suffix-"+id;
// rolling hash over every 50th conversation's full prompt. Output: mutated
// count, then hash. See ../README.md.
//
// Build:  go build -o context-deduplication.exe main.go
// Run:    context-deduplication.exe
//
// A Go string is a (pointer, length) header over immutable bytes, so
// `prompt: prompt` in each conversation shares the one prompt buffer --
// no per-object copy. The mutation concatenation allocates a new string
// and repoints only that conversation.

package main

import (
	"fmt"
	"strconv"
)

const PROMPT_LEN = 65536
const CONVS = 4000
const MOD = 1000003

type conversation struct {
	id     int64
	prompt string
}

func main() {
	b := make([]byte, PROMPT_LEN)
	for i := range b {
		b[i] = byte(32 + ((i * 31) % 95))
	}
	prompt := string(b)

	var convs []*conversation
	for i := int64(0); i < CONVS; i++ {
		convs = append(convs, &conversation{id: i, prompt: prompt})
	}

	var mutated int64
	for i := int64(0); i < CONVS; i += 100 {
		conv := convs[i]
		conv.prompt = prompt + "|suffix-" + strconv.FormatInt(conv.id, 10)
		mutated++
	}

	var h int64
	for idx := int64(0); idx < CONVS; idx += 50 {
		s := convs[idx].prompt
		for j := 0; j < len(s); j++ {
			h = (h*31 + int64(s[j])) % MOD
		}
	}

	fmt.Println(mutated)
	fmt.Println(h)
}
