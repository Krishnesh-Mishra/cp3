package main

import "fmt"

const N = 1000000
const PASSES = 4
const MOD = 65521

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func mapArr(arr []int64, f func(x int64) int64) []int64 {
	out := make([]int64, len(arr))
	for i := 0; i < len(arr); i++ {
		out[i] = f(arr[i])
	}
	return out
}

func filterArr(arr []int64, pred func(x int64) bool) []int64 {
	out := make([]int64, 0)
	for i := 0; i < len(arr); i++ {
		if pred(arr[i]) {
			out = append(out, arr[i])
		}
	}
	return out
}

func reduceArr(arr []int64, init int64, f func(acc int64, x int64) int64) int64 {
	acc := init
	for i := 0; i < len(arr); i++ {
		acc = f(acc, arr[i])
	}
	return acc
}

func main() {
	base := make([]int64, N)
	var r uint64 = 12345
	for i := 0; i < N; i++ {
		r = xsNext(r)
		base[i] = int64(r % 1000)
	}

	var total int64
	for pass := 0; pass < PASSES; pass++ {
		mapped := mapArr(base, func(x int64) int64 { return x*3 + 1 })
		filtered := filterArr(mapped, func(x int64) bool { return (x % 7) < 3 })
		reduced := reduceArr(filtered, 0, func(acc int64, x int64) int64 { return (acc*31 + x) % MOD })
		total = (total*31 + reduced) % MOD
	}
	fmt.Println(N)
	fmt.Println(total)
}
