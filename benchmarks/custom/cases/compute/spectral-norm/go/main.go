// spectral-norm (go entry) -- power iteration for the largest singular value.
// Flat []float64 arrays; A(i, j) is evaluated on the fly in the inner loops.

package main

import (
	"fmt"
	"math"
)

const N = 400
const ITERS = 10
const MOD = int64(65521)

func A(i, j int) float64 {
	den := (((i + j) * (i + j + 1)) / 2) + i + 1
	return 1.0 / float64(den)
}

func main() {
	u := make([]float64, N)
	v := make([]float64, N)
	for i := 0; i < N; i++ {
		u[i] = 1.0
	}

	for it := 0; it < ITERS; it++ {
		for i := 0; i < N; i++ {
			s := 0.0
			for j := 0; j < N; j++ {
				s += A(j, i) * u[j]
			}
			v[i] = s
		}
		for i := 0; i < N; i++ {
			s := 0.0
			for j := 0; j < N; j++ {
				s += A(i, j) * v[j]
			}
			u[i] = s
		}
	}

	ss := 0.0
	for i := 0; i < N; i++ {
		ss += u[i] * u[i]
	}
	norm := math.Sqrt(ss)

	var total int64
	q := int64(norm * 1e12)
	total = (total*31 + (q % MOD)) % MOD
	for i := 0; i < N; i++ {
		t := int64(math.Abs(u[i])*1e9) % MOD
		total = (total*31 + t) % MOD
	}

	fmt.Println(N)
	fmt.Println(total)
}
