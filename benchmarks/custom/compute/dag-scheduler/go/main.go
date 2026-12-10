// dag-scheduler (go entry) -- Kahn wavefront scheduling over a DAG.
//
// Build: go build -o dag-scheduler.exe main.go
// Run:   ./dag-scheduler.exe
//
// TASKS tasks indexed 0..TASKS-1. Task i depends on the deduplicated set
// {i-1, i/2, (31*i+17)%i} (i=0: none). The scheduler repeatedly takes the
// ready wave (unresolved-dependency count 0, not yet run), executes the
// wave concurrently (one goroutine per task, joined with a WaitGroup),
// then decrements each finished task's dependents' counts. Task i
// computes val[i] = (i+1) + sum(val[dep]) modulo MOD. After all waves,
// fold BY INDEX: total = sum(val[i]) % MOD and xor_fold = XOR of val[i].
//
// Identical constants, generation, waves, formula and output (two lines:
// total, then xor_fold) in every language entry; see ../README.md.
package main

import (
	"fmt"
	"sync"
)

const (
	tasks = 250000
	mod   = 1000000007
)

func depsOf(i int) []int {
	if i == 0 {
		return nil
	}
	out := make([]int, 0, 3)
	for _, d := range []int{i - 1, i / 2, (31*i + 17) % i} {
		seen := false
		for _, e := range out {
			if e == d {
				seen = true
				break
			}
		}
		if !seen {
			out = append(out, d)
		}
	}
	return out
}

func main() {
	deps := make([][]int, tasks)
	dependents := make([][]int, tasks)
	remaining := make([]int, tasks)
	for i := 0; i < tasks; i++ {
		deps[i] = depsOf(i)
		dependents[i] = make([]int, 0, 3)
		remaining[i] = len(deps[i])
		for _, d := range deps[i] {
			dependents[d] = append(dependents[d], i)
		}
	}

	val := make([]int, tasks)

	ready := make([]int, 0, 1)
	for i := 0; i < tasks; i++ {
		if remaining[i] == 0 {
			ready = append(ready, i)
		}
	}

	for len(ready) > 0 {
		wave := ready
		// One goroutine per wave task; the WaitGroup is the wave barrier.
		// Wave tasks only read val[dep] for deps in earlier waves (already
		// joined) and write their own val[i], so there is no data race.
		var group sync.WaitGroup
		for _, idx := range wave {
			group.Add(1)
			go func(i int) {
				defer group.Done()
				total := i + 1
				for _, d := range deps[i] {
					total += val[d]
				}
				val[i] = total % mod
			}(idx)
		}
		group.Wait()

		nxt := make([]int, 0, len(wave))
		for _, u := range wave {
			for _, w := range dependents[u] {
				remaining[w]--
				if remaining[w] == 0 {
					nxt = append(nxt, w)
				}
			}
		}
		ready = nxt
	}

	total := 0
	xorFold := 0
	for i := 0; i < tasks; i++ {
		total = (total + val[i]) % mod
		xorFold ^= val[i]
	}
	fmt.Println(total)
	fmt.Println(xorFold)
}
