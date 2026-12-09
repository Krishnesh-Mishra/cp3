package main

import "fmt"

const LEN = 200000
const PASSES = 4
const MOD = 65521

func xs_next(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func generate() []int64 {
	codes := make([]int64, LEN)
	var r uint64 = 777777
	for i := 0; i < LEN; i++ {
		r = xs_next(r)
		codes[i] = int64(r % 256)
	}
	return codes
}

func upper(c int64) int64 {
	if c >= 97 && c <= 122 {
		return c - 32
	} else if c >= 224 && c <= 254 && c != 247 {
		return c - 32
	} else if c == 255 {
		return 255
	} else {
		return c
	}
}

func foldPass(codes []int64, total0 int64) int64 {
	total := total0
	var changed int64
	for i := 0; i < LEN; i++ {
		c := codes[i]
		up := upper(c)
		if up != c {
			changed += 1
		}
		total = (total*31 + up) % MOD
	}
	total = (total*31 + changed) % MOD
	return total
}

func main() {
	codes := generate()
	var total int64
	for pass := 0; pass < PASSES; pass++ {
		total = foldPass(codes, total)
	}
	fmt.Println(LEN)
	fmt.Println(total)
}
