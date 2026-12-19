// actor-ping-pong (go entry) -- two actors exchanging messages.
//
// Build: go build -o actor-ping-pong.exe main.go
// Run:   ./actor-ping-pong.exe
//
// Two unbuffered channels, one per direction (toPong: ping -> pong,
// toPing: pong -> ping). An unbuffered send rendezvouses with the
// matching receive, which enforces the strict alternation directly:
// ping cannot send round r+1 until pong has taken round r and ping has
// taken the reply. Same workload and same output as every other entry.
package main

import "fmt"

const ROUNDS = 750000
const MOD = 1000000007

func main() {
	toPong := make(chan int64)
	toPing := make(chan int64)

	go func() {
		for i := int64(0); i < ROUNDS; i++ {
			v := <-toPong
			toPing <- v + 1
		}
	}()

	var acc int64
	var last int64
	for r := int64(0); r < ROUNDS; r++ {
		toPong <- r
		reply := <-toPing
		acc = (acc + reply) % MOD
		last = reply
	}

	fmt.Println(acc)
	fmt.Println(last)
}
