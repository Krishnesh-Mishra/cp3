// async-task-churn (go entry) -- 600,000 sequential iterations, each
// launching one fresh goroutine that is awaited immediately.
//
// Build: go build -o async-task-churn.exe main.go
// Run:   ./async-task-churn.exe
//
// Per iteration i (0..599999): payload is the 64-char string with byte
// j = byte(97 + ((i + 7*j) % 26)) for j=0..63, and sumCodes is the sum
// of its bytes. One fresh goroutine captures (i, payload, sumCodes),
// hits runtime.Gosched() three times (plus one extra Gosched when
// i % 4096 == 0), and sends i + sumCodes + len(payload) on the result
// channel. The main loop receives from that channel at once (no
// retention slice), folds total = (total + contribution) % 1000000007,
// and drops the goroutine. runtime.Gosched() is Go's zero-delay yield
// checkpoint and the async-equivalent mechanism in this shape: there
// is no resolved-promise await in Go, so the goroutine + Gosched +
// channel-receive spelling is the documented substitute (the same
// Gosched checkpoint as async-frame-capture).
//
// The output is identical to the cp3, JS, Python and Java entries.
package main

import (
	"fmt"
	"runtime"
)

const (
	iter = 600000
	mod  = 1000000007
)

func work(i int64, payload string, sumCodes int64, results chan int64) {
	runtime.Gosched()
	runtime.Gosched()
	runtime.Gosched()
	if i%4096 == 0 {
		runtime.Gosched()
	}
	results <- i + sumCodes + int64(len(payload))
}

func main() {
	results := make(chan int64, 1)
	var total int64 = 0
	for i := int64(0); i < iter; i++ {
		bytes := make([]byte, 64)
		for j := 0; j < 64; j++ {
			bytes[j] = byte(97 + ((i + 7*int64(j)) % 26))
		}
		payload := string(bytes)
		var sumCodes int64 = 0
		for j := 0; j < len(payload); j++ {
			sumCodes += int64(payload[j])
		}
		go work(i, payload, sumCodes, results)
		contribution := <-results
		total = (total + contribution) % mod
	}
	fmt.Println(total)
}
