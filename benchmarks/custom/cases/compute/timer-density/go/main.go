// timer-density (go entry) -- register 200,000 timers, cancel every third
// one immediately, then drain until every surviving timer has fired and
// print how many fired and the sum of their indices.
//
// Build: go build -o timer-density.exe main.go
// Run:   ./timer-density.exe
//
// Timer n (0-based) gets delay 300 + ((n * 7919) % 200) ms, i.e. 300-499 ms,
// so the immediate Stop() in the same loop iteration always wins the race
// against firing. Identical constants, cancel rule and output line in every
// language entry; see ../README.md.
//
// Mechanism: time.AfterFunc arms one runtime timer per call; when it fires,
// the callback runs on its own goroutine. The WaitGroup is the drain: the
// registering goroutine Adds one per timer and Dones it either from the
// callback (fired) or after a successful Stop() (cancelled).
package main

import (
	"fmt"
	"sync"
	"sync/atomic"
	"time"
)

const timerCount = 200000

func main() {
	var fired int64
	var sum int64
	var group sync.WaitGroup

	for n := 0; n < timerCount; n++ {
		delay := time.Duration(300+((n*7919)%200)) * time.Millisecond
		value := n
		group.Add(1)
		timer := time.AfterFunc(delay, func() {
			defer group.Done()
			atomic.AddInt64(&fired, 1)
			atomic.AddInt64(&sum, int64(value))
		})
		if n%3 == 0 {
			// Stop reports false only when the callback is already
			// running (it then Dones the group itself); at a >=300 ms
			// delay the immediate Stop always wins and we Done here.
			if timer.Stop() {
				group.Done()
			}
		}
	}

	group.Wait()

	fmt.Printf("fired=%d sum=%d\n", atomic.LoadInt64(&fired), atomic.LoadInt64(&sum))
}
