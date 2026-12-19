// runtime-soak (go entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + sleep(0) mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Build:  go build -o runtime-soak.exe main.go
// Run:    runtime-soak.exe
//
// Same workload, same constants and same output in every language
// entry. State init: state[a] = (97*a + 13) % MOD, so session 0's
// initial constant is 13. Each round r, sessions run in order
// a = 0..1999: msg reads the predecessor's current state (session 0
// reads its initial constant 13), msg = (pred + r) % MOD; after
// time.Sleep(0), h = (msg*31 + a + r) % MOD; state[a] =
// (state[a]*1103515245 + 12345 + h) % MOD; acc = (acc + h) % MOD.
// After rounds 39/79/119/159 all states are written to a temp file
// (one integer per line), dropped, reloaded and removed. Output:
// acc, then 1 iff memory growth < 512 MiB.
//
// RSS: runtime.MemStats.Sys (total memory obtained from the OS).
// Raw figures are never printed or folded, only the boolean. The
// suite's benchlib peak-RSS sampler is the primary observation.

package main

import (
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"time"
)

const (
	sessions    = 2000
	rounds    = 160
	mod       = 1000003
	init0     = 13
	rssLimit  = 512 * 1024 * 1024
	tmpName   = "cp3-bench-runtime-soak.txt"
)

func rssBytes() int64 {
	var m runtime.MemStats
	runtime.ReadMemStats(&m)
	return int64(m.Sys)
}

func persistAndReload(state []int64, file string) []int64 {
	var text strings.Builder
	for _, value := range state {
		fmt.Fprintf(&text, "%d\n", value)
	}
	if err := os.WriteFile(file, []byte(text.String()), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	data, err := os.ReadFile(file)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	loaded := make([]int64, 0, sessions)
	for _, line := range strings.Split(string(data), "\n") {
		if line == "" {
			continue
		}
		value, err := strconv.ParseInt(line, 10, 64)
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		loaded = append(loaded, value)
	}
	if len(loaded) != sessions {
		fmt.Fprintln(os.Stderr, "wrong session count after reload")
		os.Exit(1)
	}
	if err := os.Remove(file); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	return loaded
}

func main() {
	file := filepath.Join(os.TempDir(), tmpName)
	rssStart := rssBytes()

	state := make([]int64, sessions)
	for a := 0; a < sessions; a++ {
		state[a] = (97*int64(a) + 13) % mod
	}
	var acc int64 = 0

	for r := 0; r < rounds; r++ {
		for a := 0; a < sessions; a++ {
			var pred int64
			if a == 0 {
				pred = init0
			} else {
				pred = state[a-1]
			}
			msg := (pred + int64(r)) % mod
			time.Sleep(0) // mock response: zero-duration sleep
			h := (msg*31 + int64(a) + int64(r)) % mod
			state[a] = (state[a]*1103515245 + 12345 + h) % mod
			acc = (acc + h) % mod
		}
		if (r+1)%40 == 0 {
			loaded := persistAndReload(state, file)
			state = nil // drop the old array
			state = loaded
		}
	}

	rssOk := int64(0)
	if rssBytes()-rssStart < rssLimit {
		rssOk = 1
	}
	fmt.Println(acc)
	fmt.Println(rssOk)
}
