// async-cancellation (go entry) -- 50,000 async tasks; every even task's
// context is cancelled after all tasks have launched, and every task runs
// its cleanup.
//
// Build: go build -o async-cancellation.exe main.go
// Run:   ./async-cancellation.exe
//
// Task n waits BASE_DELAY_MS + (n % 20) ms, then adds n to firedSum. The
// main goroutine launches all 50,000 goroutines (each selecting between its
// timer and its own cancellable context), yields once, then cancels every
// even n. A task whose context fires first counts `cancelled`; every task
// counts `finallyCount` from its defer on the way out. Identical constants,
// task structure and output in every entry; see ../README.md.
//
// Mechanism difference (stated, not hidden): the goroutines park on a start
// gate that the main goroutine opens after launching all of them (the
// async-fanout Java pattern). Launching 50,000 goroutines takes long enough
// that, without the gate, the earliest timers would fire before the cancel
// loop runs; the gate keeps launch stagger out of the cancel window. The
// cancellation itself is plain context cancellation.
package main

import (
	"context"
	"fmt"
	"runtime"
	"sync"
	"sync/atomic"
	"time"
)

const (
	tasks       = 50000
	baseDelayMs = 500
)

func main() {
	var firedSum int64
	var cancelled int64
	var finallyCount int64

	cancels := make([]context.CancelFunc, tasks)
	start := make(chan struct{})
	var group sync.WaitGroup
	group.Add(tasks)
	for n := 0; n < tasks; n++ {
		ctx, cancel := context.WithCancel(context.Background())
		cancels[n] = cancel
		go func(n int, ctx context.Context) {
			defer group.Done()
			defer atomic.AddInt64(&finallyCount, 1)
			<-start
			delay := time.Duration(baseDelayMs+(n%20)) * time.Millisecond
			select {
			case <-time.After(delay):
				atomic.AddInt64(&firedSum, int64(n))
			case <-ctx.Done():
				atomic.AddInt64(&cancelled, 1)
			}
		}(n, ctx)
	}

	close(start)

	// Yield once so the launched goroutines get to run, then cancel evens.
	runtime.Gosched()
	for n := 0; n < tasks; n += 2 {
		cancels[n]()
	}

	group.Wait()

	fmt.Printf("fired_sum=%d\n", atomic.LoadInt64(&firedSum))
	fmt.Printf("cancelled=%d\n", atomic.LoadInt64(&cancelled))
	fmt.Printf("finally=%d\n", atomic.LoadInt64(&finallyCount))
}
