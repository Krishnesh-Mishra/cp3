// promise-chain (go entry) -- a 2,000,000-link chained-future drive.
//
// Build: go build -o promise-chain.exe main.go
// Run:   ./promise-chain.exe
//
// Go's standard library has no promise with then(), so this entry hand-rolls
// a minimal Future with the same shape as the C++, Python and Rust
// hand-rolled entries: Then queues the continuation (fn, next future) on
// this future and returns the next future without running anything. The loop
// below calls Then CHAIN times, building the whole chain of pending futures
// before anything runs; Resolve(0) on the head then drives every queued
// continuation iteratively with an explicit worklist (no recursion: each
// continuation's result resolves its next future, which is appended to the
// worklist). Awaiting the tail is reading its value after the drive.
//
// Every continuation takes the previous value v, counts one side-effect
// increment, and returns v + 1.
//
// The output is identical to every other language entry (see ../README.md).
package main

import "fmt"

const Chain = 2000000

type continuation struct {
	fn   func(int64) int64
	next *Future
}

// Future is a minimal queueing future: Then queues, Resolve drives.
type Future struct {
	value         int64
	done          bool
	continuations []continuation
}

func (f *Future) Then(fn func(int64) int64) *Future {
	next := &Future{}
	f.continuations = append(f.continuations, continuation{fn: fn, next: next})
	return next
}

func (f *Future) Resolve(value int64) {
	f.value = value
	f.done = true
	queue := []*Future{f}
	for index := 0; index < len(queue); index++ {
		current := queue[index]
		queue[index] = nil
		continuations := current.continuations
		current.continuations = nil
		for _, c := range continuations {
			c.next.value = c.fn(current.value)
			c.next.done = true
			queue = append(queue, c.next)
		}
	}
}

func main() {
	var side int64
	step := func(v int64) int64 {
		side++
		return v + 1
	}

	head := &Future{}
	p := head
	for i := 0; i < Chain; i++ {
		p = p.Then(step)
	}

	head.Resolve(0)

	fmt.Printf("final=%d\n", p.value)
	fmt.Printf("side=%d\n", side)
}
