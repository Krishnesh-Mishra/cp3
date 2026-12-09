package main

import "fmt"

const N = 5000000
const MOD = 65521

func main() {
	is_composite := make([]int64, N+1)
	is_composite[0] = 1
	is_composite[1] = 1
	// Odd-only marking below never touches even numbers, so every even
	// number from 4 up is composite and is marked up front.
	for i := 4; i <= N; i += 2 {
		is_composite[i] = 1
	}
	for i := 3; i*i <= N; i += 2 {
		if is_composite[i] == 0 {
			for j := i * i; j <= N; j += 2 * i {
				is_composite[j] = 1
			}
		}
	}
	var pi int64
	for i := 2; i <= N; i++ {
		if is_composite[i] == 0 {
			pi++
		}
	}
	var total int64
	for i := 2; i <= N; i++ {
		if is_composite[i] == 0 {
			total = (total*31 + int64(i%MOD)) % MOD
		}
	}
	fmt.Println(pi)
	fmt.Println(total)
}
