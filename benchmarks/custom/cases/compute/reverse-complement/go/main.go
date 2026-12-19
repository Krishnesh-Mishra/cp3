package main

import "fmt"

const LEN = 200000
const MOD = 65521

func xs_next(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

func main() {
	var state uint64 = 31337
	seq := make([]int64, 0, LEN)
	for i := int64(0); i < LEN; i++ {
		state = xs_next(state)
		seq = append(seq, int64(state%4))
	}

	counts := make([]int64, 4)
	var total int64 = 0
	for pos := LEN - 1; pos >= 0; pos-- {
		c := 3 - seq[pos]
		total = (total*31 + c) % MOD
		counts[c]++
	}
	for i := int64(0); i < 4; i++ {
		total = (total*31 + (counts[i] % MOD)) % MOD
	}

	fmt.Println(LEN)
	fmt.Println(total)
}
