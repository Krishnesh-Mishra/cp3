package main

import "fmt"

const DEPTH = 14
const PASSES = 4
const MOD = 65521

type node struct {
	value  int64
	parent *node
	left   *node
	right  *node
}

func build(depth int64, parent *node, idx int64) *node {
	n := &node{value: ((idx*31 + 7) % 10007) + 1, parent: parent}
	if depth > 0 {
		n.left = build(depth-1, n, idx*2)
		n.right = build(depth-1, n, idx*2+1)
	}
	return n
}

func visit(n *node, total int64) int64 {
	total = (total*31 + n.value) % MOD
	for p := n.parent; p != nil; p = p.parent {
		total = (total*31 + p.value) % MOD
	}
	if n.left != nil {
		total = visit(n.left, total)
	}
	if n.right != nil {
		total = visit(n.right, total)
	}
	return total
}

func main() {
	root := build(DEPTH, nil, 1)
	var total int64
	for pass := 0; pass < PASSES; pass++ {
		total = visit(root, total)
	}
	fmt.Println(32767)
	fmt.Println(total)
}
