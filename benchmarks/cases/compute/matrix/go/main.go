// matrix (go entry) -- naive i-j-k matrix multiply and transpose.
// Flat []int64 arrays in row-major order (index i * N + j).

package main

import "fmt"

const N = 128
const NN = N * N
const MOD = int64(65521)

func main() {
	a := make([]int64, NN)
	b := make([]int64, NN)
	c := make([]int64, NN)
	ct := make([]int64, NN)

	for i := 0; i < N; i++ {
		for j := 0; j < N; j++ {
			a[i*N+j] = int64(((i*31 + j*7 + 3) % 10007) - 5000)
			b[i*N+j] = int64(((i*17 + j*13 + 11) % 10007) - 5000)
		}
	}

	for i := 0; i < N; i++ {
		for j := 0; j < N; j++ {
			for k := 0; k < N; k++ {
				c[i*N+j] += a[i*N+k] * b[k*N+j]
			}
		}
	}

	var total int64
	for idx := 0; idx < NN; idx++ {
		v := ((c[idx] % MOD) + MOD) % MOD
		total = (total*31 + v) % MOD
	}

	for i := 0; i < N; i++ {
		for j := 0; j < N; j++ {
			ct[j*N+i] = c[i*N+j]
		}
	}

	for idx := 0; idx < NN; idx++ {
		v := ((ct[idx] % MOD) + MOD) % MOD
		total = (total*31 + v) % MOD
	}

	fmt.Println(N)
	fmt.Println(total)
}
