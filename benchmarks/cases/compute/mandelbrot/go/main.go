// mandelbrot (go entry) -- 600x600 Mandelbrot escape-time grid folded per row.

package main

import "fmt"

const SIZE = 600
const MAX_ITER = 50
const MOD = int64(65521)

func main() {
	var total int64
	for y := 0; y < SIZE; y++ {
		ci := (2.0*float64(y)/float64(SIZE)) - 1.0
		var rowInside int64
		for x := 0; x < SIZE; x++ {
			cr := (1.5*float64(x)/float64(SIZE)) - 1.5
			zr := 0.0
			zi := 0.0
			iter := 0
			for iter < MAX_ITER && zr*zr+zi*zi <= 4.0 {
				tmp := zr
				zr = zr*zr - zi*zi + cr
				zi = 2.0*tmp*zi + ci
				iter++
			}
			if iter == MAX_ITER {
				rowInside++
			}
		}
		total = (total*31 + (rowInside % MOD)) % MOD
	}
	fmt.Println(SIZE)
	fmt.Println(total)
}
