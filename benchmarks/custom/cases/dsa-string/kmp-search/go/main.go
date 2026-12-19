package main

import "fmt"

const LEN = 500000
const PATLEN = 16
const MOD = 65521

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func main() {
	r := uint64(86420)
	text := make([]int64, LEN)
	for i := 0; i < LEN; i++ {
		r = xsNext(r)
		text[i] = int64(r % 4)
	}

	pattern := make([]int64, PATLEN)
	for p := 0; p < PATLEN; p++ {
		r = xsNext(r)
		pattern[p] = int64(r % 4)
	}

	plants := [4]int64{1000, 100000, 250000, 499000}
	for plant := 0; plant < 4; plant++ {
		pos := plants[plant]
		for k := int64(0); k < PATLEN; k++ {
			text[pos+k] = pattern[k]
		}
	}

	pi := make([]int64, PATLEN)
	var pk int64
	for i := int64(1); i < PATLEN; i++ {
		for pk > 0 && pattern[pk] != pattern[i] {
			pk = pi[pk-1]
		}
		if pattern[pk] == pattern[i] {
			pk++
		}
		pi[i] = pk
	}

	var total int64
	for f := 0; f < PATLEN; f++ {
		total = (total*31 + pi[f]) % MOD
	}

	var count int64
	var j int64
	for i := int64(0); i < LEN; i++ {
		for j > 0 && text[i] != pattern[j] {
			j = pi[j-1]
		}
		if text[i] == pattern[j] {
			j++
		}
		if j == PATLEN {
			count++
			total = (total*31 + ((i - PATLEN + 1) % MOD)) % MOD
			j = pi[j-1]
		}
	}
	total = (total*31 + count) % MOD

	fmt.Println(count)
	fmt.Println(total)
}
