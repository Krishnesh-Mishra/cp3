package main

import "fmt"

const N = 11
const MOD = 65521

func main() {
	perm := make([]int64, N)
	for i := 0; i < N; i++ {
		perm[i] = int64(i + 1)
	}
	temp := make([]int64, N)
	count := make([]int64, N+1)
	for m := 1; m <= N; m++ {
		count[m] = int64(m)
	}
	var fact int64 = 1
	for i := 2; i <= N; i++ {
		fact *= int64(i)
	}
	var max_flips int64
	var total int64
	for p := int64(0); p < fact; p++ {
		for i := 0; i < N; i++ {
			temp[i] = perm[i]
		}
		var flips int64
		for temp[0] != 1 {
			k := temp[0]
			lo := int64(0)
			hi := k - 1
			for lo < hi {
				t := temp[lo]
				temp[lo] = temp[hi]
				temp[hi] = t
				lo++
				hi--
			}
			flips++
		}
		if flips > max_flips {
			max_flips = flips
		}
		if p%2 == 0 {
			total = (total*31 + flips) % MOD
		} else {
			total = ((total*31 - flips) % MOD + MOD) % MOD
		}
		if p+1 < fact {
			m := int64(2)
			for m <= N {
				first := perm[0]
				for j := int64(0); j < m-1; j++ {
					perm[j] = perm[j+1]
				}
				perm[m-1] = first
				if count[m] > 1 {
					count[m]--
					break
				}
				count[m] = m
				m++
			}
		}
	}
	fmt.Println(max_flips)
	fmt.Println(total)
}
