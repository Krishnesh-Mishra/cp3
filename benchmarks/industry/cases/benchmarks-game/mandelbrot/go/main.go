package main

import (
	"bufio"
	"fmt"
	"os"
	"strconv"
)

func member(cr, ci float64) bool {
	re, im, re2, im2 := 0.0, 0.0, 0.0, 0.0
	for i := 0; i < 50; i++ {
		im = 2*re*im + ci
		re = re2 - im2 + cr
		re2 = re * re
		im2 = im * im
		if re2+im2 > 4 {
			return false
		}
	}
	return true
}
func main() {
	n, _ := strconv.Atoi(os.Args[1])
	stride := (n + 7) / 8
	row := make([]byte, stride)
	out := bufio.NewWriterSize(os.Stdout, 65536)
	defer out.Flush()
	fmt.Fprintf(out, "P4\n%d %d\n", n, n)
	for y := 0; y < n; y++ {
		ci := 2*float64(y)/float64(n) - 1
		for b := 0; b < stride; b++ {
			var packed byte
			for bit := 0; bit < 8; bit++ {
				x := b*8 + bit
				packed <<= 1
				if x < n && member(2*float64(x)/float64(n)-1.5, ci) {
					packed |= 1
				}
			}
			row[b] = packed
		}
		out.Write(row)
	}
}
