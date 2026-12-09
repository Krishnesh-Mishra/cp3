// iterators-generators (go entry) -- three hand-written iterator objects
// consumed by explicit while-style loops: an array iterator, a Fibonacci
// generator-style iterator, and a range iterator. Same workload, protocol
// and output as every other entry (expected lines in the README). No
// range-over-func is used for the measured phases.
//
// Build:  go build -o iterators-generators.exe main.go
// Run:    iterators-generators.exe

package main

import "fmt"

const N = 500000
const FIB_COUNT = 100000
const RANGE_STEP = 7
const RANGE_END = 1000000
const MOD = 65521
const FIB_MOD = 1000003

func xs_next(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

type ArrayIter struct {
	arr   []int64
	index int64
	limit int64
}

func (it *ArrayIter) hasNext() bool { return it.index < it.limit }

func (it *ArrayIter) next() int64 {
	v := it.arr[it.index]
	it.index += 1
	return v
}

type FibIter struct {
	a    int64
	b    int64
	left int64
}

func (it *FibIter) hasNext() bool { return it.left > 0 }

func (it *FibIter) next() int64 {
	v := it.a
	na := it.b
	nb := (it.a + it.b) % FIB_MOD
	it.a = na
	it.b = nb
	it.left -= 1
	return v
}

type RangeIter struct {
	cur  int64
	step int64
	end  int64
}

func (it *RangeIter) hasNext() bool { return it.cur < it.end }

func (it *RangeIter) next() int64 {
	v := it.cur
	it.cur += it.step
	return v
}

func main() {
	r := uint64(12345)
	arr := make([]int64, 0, N)
	for i := int64(0); i < N; i++ {
		r = xs_next(r)
		arr = append(arr, int64(r%100000))
	}

	var consumed int64 = 0
	var total int64 = 0

	arrayIter := &ArrayIter{arr: arr, index: 0, limit: N}
	for arrayIter.hasNext() {
		v := arrayIter.next()
		consumed += 1
		total = (total*31 + (v % MOD)) % MOD
	}

	fibIter := &FibIter{a: 0, b: 1, left: FIB_COUNT}
	for fibIter.hasNext() {
		v := fibIter.next()
		consumed += 1
		total = (total*31 + (v % MOD)) % MOD
	}

	rangeIter := &RangeIter{cur: 0, step: RANGE_STEP, end: RANGE_END}
	for rangeIter.hasNext() {
		v := rangeIter.next()
		consumed += 1
		total = (total*31 + (v % MOD)) % MOD
	}

	fmt.Println(consumed)
	fmt.Println(total)
}
