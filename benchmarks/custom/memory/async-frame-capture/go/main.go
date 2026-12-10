// async-frame-capture (go entry) -- 80,000 concurrent goroutines, each
// retaining a payload on its goroutine stack across two yield points.
//
// Build: go build -o async-frame-capture.exe main.go
// Run:   ./async-frame-capture.exe
//
// Task i builds a Payload (a=i, b=(i*31)%1000, arr=[i..i+15],
// s=32 chars byte(97+((i+7*j)%26))), yields twice with runtime.Gosched
// (Go's zero-delay yield; there is no timer sleep(0) in this shape), then
// computes a+b+sum(arr)+sum(bytes of s) into its indexed slot. All
// goroutines are launched first (parked on a start gate main closes after
// the launch loop, the async-cancellation Go pattern), joined with a
// sync.WaitGroup, and folded by index: total=(total*31+v)%1000003.
//
// The output is identical to the cp3, JS, Python and Java entries.
package main

import (
	"fmt"
	"runtime"
	"sync"
)

const (
	frames = 80000
	mod    = 1000003
)

type Payload struct {
	a   int64
	b   int64
	arr []int64
	s   string
}

func makePayload(i int64) Payload {
	arr := make([]int64, 16)
	for k := 0; k < 16; k++ {
		arr[k] = i + int64(k)
	}
	bytes := make([]byte, 32)
	for j := 0; j < 32; j++ {
		bytes[j] = byte(97 + ((i + 7*int64(j)) % 26))
	}
	return Payload{a: i, b: (i * 31) % 1000, arr: arr, s: string(bytes)}
}

func contribution(p Payload) int64 {
	total := p.a + p.b
	for _, v := range p.arr {
		total += v
	}
	for j := 0; j < len(p.s); j++ {
		total += int64(p.s[j])
	}
	return total
}

func main() {
	contributions := make([]int64, frames)
	start := make(chan struct{})
	var group sync.WaitGroup
	group.Add(frames)
	for i := 0; i < frames; i++ {
		go func(n int64) {
			defer group.Done()
			<-start
			payload := makePayload(n)
			runtime.Gosched()
			runtime.Gosched()
			contributions[n] = contribution(payload)
		}(int64(i))
	}
	close(start)
	group.Wait()

	var folded int64 = 0
	for _, value := range contributions {
		folded = (folded*31 + value) % mod
	}
	fmt.Println(folded)
}
