// k-nucleotide (go entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written array indexed
// by the base-4 code of each k-mer; no builtin map is used.
//
// Build:  go build -o k-nucleotide.exe main.go
// Run:    k-nucleotide.exe
//
// Expected output: 200000 then 32755.

package main

import "fmt"

const LEN = 200000
const MOD = 65521

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func main() {
	r := uint64(99991)
	seq := make([]int64, LEN)
	for i := int64(0); i < LEN; i++ {
		r = xsNext(r)
		seq[i] = int64(r % 4)
	}

	var total int64
	for k := int64(1); k <= 4; k++ {
		var size int64 = 1
		for t0 := int64(0); t0 < k; t0++ {
			size = size * 4
		}
		counts := make([]int64, size)
		for pos := int64(0); pos <= LEN-k; pos++ {
			var idx int64
			for t := int64(0); t < k; t++ {
				idx = idx*4 + seq[pos+t]
			}
			counts[idx] += 1
		}
		var maxIdx int64
		var maxCount int64
		for sIdx := int64(0); sIdx < size; sIdx++ {
			if counts[sIdx] > maxCount {
				maxCount = counts[sIdx]
				maxIdx = sIdx
			}
		}
		for f := int64(0); f < size; f++ {
			total = (total*31 + (counts[f] % MOD)) % MOD
		}
		total = (total*31 + maxIdx) % MOD
		total = (total*31 + (maxCount % MOD)) % MOD
	}

	fmt.Println(LEN)
	fmt.Println(total)
}
