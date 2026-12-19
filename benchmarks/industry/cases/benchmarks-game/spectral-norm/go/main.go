package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

func element(i, j int) float64 { s := int64(i + j); return 1 / float64(s*(s+1)/2+int64(i)+1) }
func apply(input, output []float64, transpose bool) {
	for i := range input {
		sum := 0.0
		for j, x := range input {
			if transpose {
				sum += element(j, i) * x
			} else {
				sum += element(i, j) * x
			}
		}
		output[i] = sum
	}
}
func normal(input, output, scratch []float64) {
	apply(input, scratch, false)
	apply(scratch, output, true)
}
func main() {
	n, _ := strconv.Atoi(os.Args[1])
	u, v, scratch := make([]float64, n), make([]float64, n), make([]float64, n)
	for i := range u {
		u[i] = 1
	}
	for i := 0; i < 10; i++ {
		normal(u, v, scratch)
		normal(v, u, scratch)
	}
	uv, vv := 0.0, 0.0
	for i := range u {
		uv += u[i] * v[i]
		vv += v[i] * v[i]
	}
	fmt.Printf("%.9f\n", math.Sqrt(uv/vv))
}
