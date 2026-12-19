package main

import (
	"fmt"
	"os"
	"strconv"
)

func main() {
	n, _ := strconv.Atoi(os.Args[1])
	perm, scratch, rot := make([]int, n), make([]int, n), make([]int, n+1)
	for i := range perm {
		perm[i] = i + 1
		rot[i+1] = i + 1
	}
	sign, checksum, maximum := 1, int64(0), 0
	for {
		copy(scratch, perm)
		flips := 0
		for scratch[0] != 1 {
			for lo, hi := 0, scratch[0]-1; lo < hi; lo, hi = lo+1, hi-1 {
				scratch[lo], scratch[hi] = scratch[hi], scratch[lo]
			}
			flips++
		}
		if flips > maximum {
			maximum = flips
		}
		checksum += int64(sign * flips)
		sign = -sign
		width := 2
		for width <= n {
			first := perm[0]
			copy(perm[:width-1], perm[1:width])
			perm[width-1] = first
			rot[width]--
			if rot[width] > 0 {
				break
			}
			rot[width] = width
			width++
		}
		if width > n {
			break
		}
	}
	fmt.Printf("%d\nPfannkuchen(%d) = %d\n", checksum, n, maximum)
}
