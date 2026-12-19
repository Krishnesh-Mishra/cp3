// actor-mailbox (go entry) -- hand-rolled per-actor queues, simulated
// sequentially in one goroutine (no stdlib actor primitive is used).
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5, uint32 wrap)
// and enqueues value (msg*31+7)%10007 on that actor if its queue
// length (slice len minus head index) is below CAP, else counts an
// overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum. Plain loop: no yield is inserted between passes.
//
// Same workload and same output as every other language entry (see
// the task README).
package main

import "fmt"

const (
	actors       = 2000
	capacity     = 128
	msgs         = 3000000
	drainPerPass = 64
)

func main() {
	queues := make([][]int64, actors)
	for i := range queues {
		queues[i] = make([]int64, 0, capacity)
	}
	heads := make([]int64, actors)

	var state uint32 = 2654435769
	var overflow int64
	for msg := int64(0); msg < msgs; msg++ {
		state ^= state << 13
		state ^= state >> 17
		state ^= state << 5
		target := int64(state % actors)
		value := (msg*31 + 7) % 10007
		if int64(len(queues[target]))-heads[target] < capacity {
			queues[target] = append(queues[target], value)
		} else {
			overflow++
		}
	}

	var drained int64
	var sum int64
	for {
		var drainedThisPass int64
		for actor := int64(0); actor < actors; actor++ {
			var taken int64
			for taken < drainPerPass && heads[actor] < int64(len(queues[actor])) {
				sum += queues[actor][heads[actor]]
				heads[actor]++
				drained++
				drainedThisPass++
				taken++
			}
		}
		if drainedThisPass == 0 {
			break
		}
	}

	fmt.Println(drained)
	fmt.Println(sum)
	fmt.Println(overflow)
}
