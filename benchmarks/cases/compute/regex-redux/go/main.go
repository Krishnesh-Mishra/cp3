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
	// Generate LEN codes 0..7 from the xorshift64 stream seeded with
	// 2718: the base code is next % 4 (a, c, g, t), and every 1000th
	// position draws again and overrides with 4 + (next % 4)
	// (b, d, h, v).
	codes := make([]int64, LEN)
	var state uint64 = 2718
	for pos := 0; pos < LEN; pos++ {
		state = xs_next(state)
		code := int64(state % 4)
		if pos%1000 == 999 {
			state = xs_next(state)
			code = 4 + int64(state%4)
		}
		codes[pos] = code
	}

	var total int64

	// Phase 1: count each code 0..7 over the text and fold the counts.
	counts := make([]int64, 8)
	for i := 0; i < LEN; i++ {
		code := codes[i]
		counts[code] = counts[code] + 1
	}
	for c := 0; c < 8; c++ {
		total = (total*31 + (counts[c] % MOD)) % MOD
	}

	// Phase 2: hand-filter, keeping only codes 0..3 and dropping
	// 4..7; fold each kept code in order, then the drop count.
	var filtered []int64
	var replacements int64
	for j := 0; j < LEN; j++ {
		code := codes[j]
		if code >= 0 && code <= 3 {
			filtered = append(filtered, code)
		} else {
			replacements = replacements + 1
		}
	}
	for k := 0; k < len(filtered); k++ {
		total = (total*31 + filtered[k]) % MOD
	}
	total = (total*31 + replacements) % MOD

	// Phase 3: recount codes 0..3 over the filtered array and fold.
	recount := make([]int64, 4)
	for m := 0; m < len(filtered); m++ {
		code := filtered[m]
		recount[code] = recount[code] + 1
	}
	for r := 0; r < 4; r++ {
		total = (total*31 + (recount[r] % MOD)) % MOD
	}

	fmt.Println(LEN)
	fmt.Println(total)
}
