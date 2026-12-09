package main

import "fmt"

const N = 200000
const MOD = 65521

func xs_next(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func generate() []int32 {
	arr := make([]int32, N)
	var r uint64 = 12345
	for i := 0; i < N; i++ {
		r = xs_next(r)
		arr[i] = int32(r % 1000000)
	}
	return arr
}

func sortRange(arr []int32, tmp []int32, lo int, hi int, cmp func(a int32, b int32) bool) {
	if hi-lo <= 1 {
		return
	}
	mid := (lo + hi) / 2
	sortRange(arr, tmp, lo, mid, cmp)
	sortRange(arr, tmp, mid, hi, cmp)
	i := lo
	j := mid
	k := lo
	for i < mid && j < hi {
		if cmp(arr[i], arr[j]) {
			tmp[k] = arr[i]
			i++
		} else {
			tmp[k] = arr[j]
			j++
		}
		k++
	}
	for i < mid {
		tmp[k] = arr[i]
		i++
		k++
	}
	for j < hi {
		tmp[k] = arr[j]
		j++
		k++
	}
	p := lo
	for p < hi {
		arr[p] = tmp[p]
		p++
	}
}

func sortWithComparator(arr []int32, cmp func(a int32, b int32) bool) {
	tmp := make([]int32, N)
	sortRange(arr, tmp, 0, N, cmp)
}

func fold(arr []int32, total int32) int32 {
	for i := 0; i < N; i++ {
		total = (total*31 + arr[i]) % MOD
	}
	return total
}

func main() {
	var total int32
	arr := generate()
	sortWithComparator(arr, func(a int32, b int32) bool { return a < b })
	total = fold(arr, total)
	arr = generate()
	sortWithComparator(arr, func(a int32, b int32) bool { return a > b })
	total = fold(arr, total)
	fmt.Println(N)
	fmt.Println(total)
}
