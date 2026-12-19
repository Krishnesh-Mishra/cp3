package main

import (
	"fmt"
	"os"
	"strconv"
)

type node struct{ left, right *node }

func build(depth int) *node {
	if depth == 0 {
		return &node{}
	}
	return &node{build(depth - 1), build(depth - 1)}
}
func count(n *node) int64 {
	if n.left == nil {
		return 1
	}
	return 1 + count(n.left) + count(n.right)
}
func main() {
	maximum, _ := strconv.Atoi(os.Args[1])
	if maximum < 6 {
		maximum = 6
	}
	stretch := maximum + 1
	fmt.Printf("stretch tree of depth %d\t check: %d\n", stretch, count(build(stretch)))
	long := build(maximum)
	for depth := 4; depth <= maximum; depth += 2 {
		iterations := int64(1) << (maximum - depth + 4)
		var total int64
		for i := int64(0); i < iterations; i++ {
			total += count(build(depth))
		}
		fmt.Printf("%d\t trees of depth %d\t check: %d\n", iterations, depth, total)
	}
	fmt.Printf("long lived tree of depth %d\t check: %d\n", maximum, count(long))
}
