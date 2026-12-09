package main

import "fmt"

const INT_N = 1000000
const STRING_N = 100000
const OBJECT_N = 200000
const STRING_LEN = 8
const MOD = 65521

type item struct {
	key int64
	tag int64
}

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func compareStr(a string, b string) int {
	n := len(a)
	if len(b) < n {
		n = len(b)
	}
	for i := 0; i < n; i++ {
		ca := a[i]
		cb := b[i]
		if ca != cb {
			if ca < cb {
				return -1
			}
			return 1
		}
	}
	if len(a) < len(b) {
		return -1
	}
	if len(a) > len(b) {
		return 1
	}
	return 0
}

func sortInts(a []int32, aux []int32) {
	n := len(a)
	width := 1
	for width < n {
		for lo := 0; lo < n; lo += 2 * width {
			mid := lo + width
			if mid > n {
				mid = n
			}
			hi := lo + 2*width
			if hi > n {
				hi = n
			}
			if mid < hi {
				i, j, k := lo, mid, lo
				for i < mid && j < hi {
					if a[i] <= a[j] {
						aux[k] = a[i]
						i++
					} else {
						aux[k] = a[j]
						j++
					}
					k++
				}
				for i < mid {
					aux[k] = a[i]
					i++
					k++
				}
				for j < hi {
					aux[k] = a[j]
					j++
					k++
				}
				for p := lo; p < hi; p++ {
					a[p] = aux[p]
				}
			}
		}
		width *= 2
	}
}

func sortStrings(a []string, aux []string) {
	n := len(a)
	width := 1
	for width < n {
		for lo := 0; lo < n; lo += 2 * width {
			mid := lo + width
			if mid > n {
				mid = n
			}
			hi := lo + 2*width
			if hi > n {
				hi = n
			}
			if mid < hi {
				i, j, k := lo, mid, lo
				for i < mid && j < hi {
					if compareStr(a[i], a[j]) <= 0 {
						aux[k] = a[i]
						i++
					} else {
						aux[k] = a[j]
						j++
					}
					k++
				}
				for i < mid {
					aux[k] = a[i]
					i++
					k++
				}
				for j < hi {
					aux[k] = a[j]
					j++
					k++
				}
				for p := lo; p < hi; p++ {
					a[p] = aux[p]
				}
			}
		}
		width *= 2
	}
}

func sortItems(a []item, aux []item) {
	n := len(a)
	width := 1
	for width < n {
		for lo := 0; lo < n; lo += 2 * width {
			mid := lo + width
			if mid > n {
				mid = n
			}
			hi := lo + 2*width
			if hi > n {
				hi = n
			}
			if mid < hi {
				i, j, k := lo, mid, lo
				for i < mid && j < hi {
					if a[i].key <= a[j].key {
						aux[k] = a[i]
						i++
					} else {
						aux[k] = a[j]
						j++
					}
					k++
				}
				for i < mid {
					aux[k] = a[i]
					i++
					k++
				}
				for j < hi {
					aux[k] = a[j]
					j++
					k++
				}
				for p := lo; p < hi; p++ {
					a[p] = aux[p]
				}
			}
		}
		width *= 2
	}
}

func main() {
	r := uint64(12345)
	var total int64

	ints := make([]int32, INT_N)
	for i := 0; i < INT_N; i++ {
		r = xsNext(r)
		ints[i] = int32(r % 1000000)
	}
	sortInts(ints, make([]int32, INT_N))
	for _, v := range ints {
		total = (total*31 + (int64(v) % MOD)) % MOD
	}

	strings := make([]string, STRING_N)
	for i := 0; i < STRING_N; i++ {
		b := make([]byte, STRING_LEN)
		for j := 0; j < STRING_LEN; j++ {
			r = xsNext(r)
			b[j] = byte('a' + int(r%26))
		}
		strings[i] = string(b)
	}
	sortStrings(strings, make([]string, STRING_N))
	for _, s := range strings {
		for j := 0; j < len(s); j++ {
			total = (total*31 + int64(s[j])) % MOD
		}
	}

	items := make([]item, OBJECT_N)
	for i := 0; i < OBJECT_N; i++ {
		r = xsNext(r)
		items[i] = item{key: int64(r % 100000), tag: int64(i)}
	}
	sortItems(items, make([]item, OBJECT_N))
	for _, it := range items {
		total = (total*31 + (it.tag % MOD)) % MOD
	}

	fmt.Println(INT_N)
	fmt.Println(total)
}
