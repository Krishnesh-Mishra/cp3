package main

import "fmt"

const SUBS = 2000
const BROADCASTS = 15
const PAYLOAD_LEN = 1024
const MOD = 1000000007

func makeSubscriber(s int64, total *int64, invocations *int64) func(string) {
	return func(payload string) {
		var h int64
		for i := 0; i < len(payload); i++ {
			h = (h*31 + int64(payload[i])) % MOD
		}
		*total = (*total*31 + h + s) % MOD
		*invocations++
	}
}

func main() {
	var total int64
	var invocations int64

	payloadBytes := make([]byte, PAYLOAD_LEN)
	for i := 0; i < PAYLOAD_LEN; i++ {
		payloadBytes[i] = byte(32 + ((i * 37) % 95))
	}
	payload := string(payloadBytes)

	subscribers := make([]func(string), SUBS)
	for s := 0; s < SUBS; s++ {
		subscribers[s] = makeSubscriber(int64(s), &total, &invocations)
	}

	// Go has no async functions: each broadcast invocation runs the
	// subscriber on its own goroutine and the main goroutine waits on
	// done before the next invocation, which is the sequential
	// await-equivalent used by the async-fanout Go entry.
	done := make(chan struct{}, 1)
	for b := 0; b < BROADCASTS; b++ {
		for s := 0; s < SUBS; s++ {
			subscriber := subscribers[s]
			go func() {
				subscriber(payload)
				done <- struct{}{}
			}()
			<-done
		}
	}

	fmt.Println(invocations)
	fmt.Println(total)
}
