// ast-interp (go entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Children are constructor-injected; eval normalizes every result with
// foldEval so the values stay in i64 (see README).
//
// Expected output: 742 then 35079.
package main

import "fmt"

const DEPTH int64 = 10
const REPEATS int64 = 2000
const MOD int64 = 65521
const SEED uint64 = 99991

var rngState uint64 = SEED
var createdNodes int64 = 0

type Node struct {
	kind  int64
	value int64
	left  *Node
	right *Node
}

func foldEval(v int64) int64 {
	return ((v % MOD) + MOD) % MOD
}

func xsNext(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

func build(depth int64) *Node {
	rngState = xsNext(rngState)
	r := rngState
	createdNodes++
	if depth == 0 {
		return &Node{kind: 0, value: int64(r%100) - 50}
	}
	kind := int64(r%4) + 1
	if kind == 1 {
		left := build(depth - 1)
		return &Node{kind: kind, left: left}
	}
	left := build(depth - 1)
	right := build(depth - 1)
	return &Node{kind: kind, left: left, right: right}
}

func countNodes(node *Node) int64 {
	if node == nil {
		return 0
	}
	return 1 + countNodes(node.left) + countNodes(node.right)
}

func evalNode(node *Node) int64 {
	if node == nil {
		return 0
	}
	if node.kind == 0 {
		return foldEval(node.value)
	}
	if node.kind == 1 {
		return foldEval(-evalNode(node.left))
	}
	if node.kind == 2 {
		return foldEval(evalNode(node.left) + evalNode(node.right))
	}
	if node.kind == 3 {
		return foldEval(evalNode(node.left) * evalNode(node.right))
	}
	return foldEval(evalNode(node.left) - evalNode(node.right))
}

func main() {
	root := build(DEPTH)
	nodeCount := countNodes(root)
	var total int64
	for pass := int64(0); pass < REPEATS; pass++ {
		total = (total*31 + foldEval(evalNode(root))) % MOD
	}
	fmt.Println(nodeCount)
	fmt.Println(total)
}
