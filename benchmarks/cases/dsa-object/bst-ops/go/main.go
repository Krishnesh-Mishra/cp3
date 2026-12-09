package main

import "fmt"

const ITERATIONS = 100000
const KEY_MOD = 1000000
const MOD = 65521

var size int64

type node struct {
	key   int64
	left  *node
	right *node
}

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func insert(root *node, key int64) *node {
	if root == nil {
		size++
		return &node{key: key}
	}
	if key < root.key {
		root.left = insert(root.left, key)
	} else if key > root.key {
		root.right = insert(root.right, key)
	}
	return root
}

// Search returns steps when found and -steps when not found (0 for an
// empty tree); steps counts the nodes visited.
func search(root *node, key int64) int64 {
	if root == nil {
		return 0
	}
	if key == root.key {
		return 1
	}
	var rest int64
	if key < root.key {
		rest = search(root.left, key)
	} else {
		rest = search(root.right, key)
	}
	if rest > 0 {
		return rest + 1
	}
	if rest < 0 {
		return rest - 1
	}
	return -1
}

func minKey(root *node) int64 {
	if root.left == nil {
		return root.key
	}
	return minKey(root.left)
}

func deleteNode(root *node, key int64) *node {
	if root == nil {
		return nil
	}
	if key < root.key {
		root.left = deleteNode(root.left, key)
		return root
	}
	if key > root.key {
		root.right = deleteNode(root.right, key)
		return root
	}
	if root.left == nil {
		size--
		return root.right
	}
	if root.right == nil {
		size--
		return root.left
	}
	succ := minKey(root.right)
	root.key = succ
	root.right = deleteNode(root.right, succ)
	return root
}

func main() {
	var root *node
	r := uint64(12345)
	for i := 0; i < ITERATIONS; i++ {
		r = xsNext(r)
		key := int64(r % KEY_MOD)
		root = insert(root, key)
	}

	var total int64
	var foundCount2 int64
	r = 12345
	for i := 0; i < ITERATIONS; i++ {
		r = xsNext(r)
		key := int64(r % KEY_MOD)
		result := search(root, key)
		steps := result
		if steps < 0 {
			steps = -steps
		}
		total = (total*31 + steps) % MOD
		if result > 0 {
			total = (total*31 + key) % MOD
			foundCount2++
		}
	}
	_ = foundCount2

	r = 12345
	for i := 0; i < ITERATIONS; i++ {
		r = xsNext(r)
		key := int64(r % KEY_MOD)
		if i%2 == 0 {
			root = deleteNode(root, key)
		}
	}

	r = 12345
	for i := 0; i < ITERATIONS; i++ {
		r = xsNext(r)
		key := int64(r % KEY_MOD)
		result := search(root, key)
		steps := result
		if steps < 0 {
			steps = -steps
		}
		total = (total*31 + steps) % MOD
		if result > 0 {
			total = (total*31 + key) % MOD
		}
	}

	fmt.Println(size)
	fmt.Println(total)
}
