package main

import "fmt"

const LEN = 1000000
const MOD = 65521

func xs_next(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

type CharIter struct {
	arr   []int64
	index int64
}

func (it *CharIter) hasNext() bool { return it.index < int64(len(it.arr)) }

func (it *CharIter) next() int64 {
	v := it.arr[it.index]
	it.index += 1
	return v
}

func main() {
	r := uint64(97531)
	codes := make([]int64, 0, LEN)
	for i := int64(0); i < LEN; i++ {
		r = xs_next(r)
		codes = append(codes, 97+int64(r%26))
	}

	var total int64 = 0
	var vowels int64 = 0

	// Style 1: index loop.
	for i := int64(0); i < LEN; i++ {
		code := codes[i]
		total = (total*31 + code) % MOD
		if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
			vowels += 1
		}
	}
	total = (total*31 + vowels) % MOD

	// Style 2: iterator object.
	vowels = 0
	charIter := &CharIter{arr: codes, index: 0}
	for charIter.hasNext() {
		code := charIter.next()
		total = (total*31 + code) % MOD
		if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
			vowels += 1
		}
	}
	total = (total*31 + vowels) % MOD

	// Style 3: reverse index loop.
	vowels = 0
	for i := int64(LEN - 1); i >= 0; i-- {
		code := codes[i]
		total = (total*31 + code) % MOD
		if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
			vowels += 1
		}
	}
	total = (total*31 + vowels) % MOD

	fmt.Println(LEN)
	fmt.Println(total)
}
