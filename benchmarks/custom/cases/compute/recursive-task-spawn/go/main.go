// recursive-task-spawn (go entry) -- recursive async task tree.
//
// Build: go build -o recursive-task-spawn.exe main.go
// Run:   ./recursive-task-spawn.exe
//
// Tree (identical in every entry): FANOUT=3, DEPTH=10 (levels 0..10,
// 88573 nodes). Root is node(0, 0); the children of node(depth, index)
// are node(depth+1, index*FANOUT + k + 1) for k = 0, 1, 2.
//
// node(depth, index):
//   runtime.Gosched()              // cooperative yield, before anything else
//   if cancelled.Load() { return 0 }
//   own = (index*31 + depth) % MOD
//   if depth == DEPTH { return own }
//   spawn FANOUT child goroutines concurrently, join with a WaitGroup
//   return (own + sum(children)) % MOD
//
// Phase A runs with the token clear. Phase B sets the token before the
// root task starts, so the root alone visits the checkpoint, returns 0
// and spawns nothing. Go has no timers in this entry (the async-fanout
// precedent): Gosched is the zero-delay yield checkpoint in the same
// position. Output is identical in every entry; see ../README.md.
package main

import (
	"fmt"
	"runtime"
	"sync"
	"sync/atomic"
)

const (
	fanout = 3
	depth  = 10
	mod    = 1000000007
)

var cancelled atomic.Bool

func node(d int64, index int64) int64 {
	runtime.Gosched()
	if cancelled.Load() {
		return 0
	}
	own := (index*31 + d) % mod
	if d >= depth {
		return own
	}
	results := make(chan int64, fanout)
	var group sync.WaitGroup
	group.Add(fanout)
	for k := int64(0); k < fanout; k++ {
		go func(child int64) {
			defer group.Done()
			results <- node(d+1, child)
		}(index*fanout + k + 1)
	}
	group.Wait()
	close(results)

	sum := own
	for value := range results {
		sum = (sum + value) % mod
	}
	return sum
}

func main() {
	phaseA := node(0, 0)
	cancelled.Store(true)
	phaseB := node(0, 0)

	fmt.Printf("phaseA=%d\n", phaseA)
	fmt.Printf("phaseB=%d\n", phaseB)
}
