package main

import "fmt"

const SEG_LEN = 250000
const MOD = 65521

func xsNext(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

func main() {
	state := uint64(12345)
	var total int32

	// Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
	one := make([]int32, 0, SEG_LEN)
	for i := 0; i < SEG_LEN; i++ {
		state = xsNext(state)
		one = append(one, int32(state%26))
	}
	countOne := 0
	for i := 0; i < SEG_LEN; i++ {
		total = (total*31 + one[i]) % MOD
		countOne++
	}

	// Segment THREE: 250000 residues repeating "acgtacgtac"
	// (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
	pattern := [10]int32{0, 2, 6, 19, 0, 2, 6, 19, 0, 2}
	three := make([]int32, 0, SEG_LEN)
	for i := 0; i < SEG_LEN; i++ {
		three = append(three, pattern[i%10])
	}
	countThree := 0
	for i := 0; i < SEG_LEN; i++ {
		total = (total*31 + three[i]) % MOD
		countThree++
	}

	// Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
	// same stream (weights a=30, c=20, g=20, t=30).
	two := make([]int32, 0, SEG_LEN)
	for i := 0; i < SEG_LEN; i++ {
		state = xsNext(state)
		draw := state % 100
		var code int32
		if draw < 30 {
			code = 0
		} else if draw < 50 {
			code = 2
		} else if draw < 70 {
			code = 6
		} else {
			code = 19
		}
		two = append(two, code)
	}
	countTwo := 0
	for i := 0; i < SEG_LEN; i++ {
		total = (total*31 + two[i]) % MOD
		countTwo++
	}

	fmt.Println(countOne + countThree + countTwo)
	fmt.Println(total)
}
