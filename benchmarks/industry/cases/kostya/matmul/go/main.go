package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

func matrix(n int, seed float64) []float64 {
	a := make([]float64, n*n)
	t := seed / float64(n) / float64(n)
	for i := 0; i < n; i++ {
		for j := 0; j < n; j++ {
			a[i*n+j] = t * float64(i-j) * float64(i+j)
		}
	}
	return a
}
func calc(size int) float64 {
	half := size / 2
	n := half * 2
	a, b := matrix(n, 1), matrix(n, 2)
	t, d := make([]float64, n*n), make([]float64, n*n)
	for i := 0; i < n; i++ {
		for j := 0; j < n; j++ {
			t[i*n+j] = b[j*n+i]
		}
	}
	for i := 0; i < n; i++ {
		for j := 0; j < n; j++ {
			v := 0.0
			for k := 0; k < n; k++ {
				v += a[i*n+k] * t[j*n+k]
			}
			d[i*n+j] = v
		}
	}
	return d[half*n+half]
}
func main() {
	if math.Abs(calc(101)+18.67) > .1 {
		panic("self-test")
	}
	n, _ := strconv.Atoi(os.Args[1])
	phase := os.Getenv("CP3_KOSTYA_PHASE") != ""
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:start")
	}
	v := calc(n)
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:stop")
	}
	fmt.Printf("%.17g\n", v)
}
