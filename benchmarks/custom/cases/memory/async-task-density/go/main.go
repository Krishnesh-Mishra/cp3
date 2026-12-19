// async-task-density (go entry) -- 80,000 goroutines suspended on one
// shared gate channel, then released all at once.
//
// Build: go build -o async-task-density.exe main.go
// Run:   ./async-task-density.exe
//
// Task i builds a Payload (s=256 chars byte(97+((i+7*j)%26)) for
// j=0..255, sumCodes=sum of the bytes of s), signals that it has built
// its payload, then blocks receiving on the shared gate channel with
// the payload (string bytes, index, sumCodes) live on its goroutine
// stack, then returns i + sumCodes + len(s) into its indexed slot.
// Main waits until every goroutine has signalled (so all payloads
// exist), holds the gate closed-to-nobody for 1500ms (the hold the
// suite RSS sampler catches), then closes the gate channel -- a closed
// channel broadcasts to every receiver -- joins all goroutines with a
// sync.WaitGroup, and folds the contributions as a commutative sum
// mod 1000000007. Output is two lines: the joined count, then the sum.
//
// The output is identical to the cp3, JS, Python and Java entries.
package main

import (
	"fmt"
	"sync"
	"time"
)

const (
	frames = 80000
	mod    = 1000000007
	hold   = 1500 * time.Millisecond
)

type Payload struct {
	i        int64
	s        string
	sumCodes int64
}

func makePayload(i int64) Payload {
	bytes := make([]byte, 256)
	for j := 0; j < 256; j++ {
		bytes[j] = byte(97 + ((i + 7*int64(j)) % 26))
	}
	s := string(bytes)
	var sumCodes int64 = 0
	for j := 0; j < len(s); j++ {
		sumCodes += int64(s[j])
	}
	return Payload{i: i, s: s, sumCodes: sumCodes}
}

func main() {
	contributions := make([]int64, frames)
	gate := make(chan struct{})
	var arrivedGroup sync.WaitGroup
	arrivedGroup.Add(frames)
	var doneGroup sync.WaitGroup
	doneGroup.Add(frames)
	for i := 0; i < frames; i++ {
		go func(n int64) {
			defer doneGroup.Done()
			payload := makePayload(n)
			arrivedGroup.Done()
			<-gate
			contributions[n] = payload.i + payload.sumCodes + int64(len(payload.s))
		}(int64(i))
	}
	arrivedGroup.Wait()

	time.Sleep(hold)
	close(gate)
	doneGroup.Wait()

	var total int64 = 0
	for _, value := range contributions {
		total = (total + value) % mod
	}
	fmt.Println(len(contributions))
	fmt.Println(total)
}
