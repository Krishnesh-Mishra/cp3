package main

import "fmt"

const N = 100000
const MOD = 65521

var g_size int64
var g_steps int64

type node struct {
	key    int64
	height int64
	left   *node
	right  *node
}

func height(n *node) int64 {
	if n == nil {
		return 0
	}
	return n.height
}

func balance(n *node) int64 {
	if n == nil {
		return 0
	}
	return height(n.left) - height(n.right)
}

func updateHeight(n *node) {
	lh := height(n.left)
	rh := height(n.right)
	if lh > rh {
		n.height = 1 + lh
	} else {
		n.height = 1 + rh
	}
}

func rotateRight(y *node) *node {
	x := y.left
	t := x.right
	x.right = y
	y.left = t
	updateHeight(y)
	updateHeight(x)
	return x
}

func rotateLeft(x *node) *node {
	y := x.right
	t := y.left
	y.left = x
	x.right = t
	updateHeight(x)
	updateHeight(y)
	return y
}

func insertKey(root *node, key int64) *node {
	if root == nil {
		g_size += 1
		return &node{key: key, height: 1, left: nil, right: nil}
	}
	if key < root.key {
		root.left = insertKey(root.left, key)
	} else if key > root.key {
		root.right = insertKey(root.right, key)
	} else {
		return root
	}
	updateHeight(root)
	bal := balance(root)
	if bal > 1 && root.left != nil {
		if key < root.left.key {
			return rotateRight(root)
		}
		if key > root.left.key {
			root.left = rotateLeft(root.left)
			return rotateRight(root)
		}
	}
	if bal < -1 && root.right != nil {
		if key > root.right.key {
			return rotateLeft(root)
		}
		if key < root.right.key {
			root.right = rotateRight(root.right)
			return rotateLeft(root)
		}
	}
	return root
}

func minKey(n *node) int64 {
	cur := n
	for cur.left != nil {
		cur = cur.left
	}
	return cur.key
}

func deleteKey(root *node, key int64) *node {
	if root == nil {
		return nil
	}
	if key < root.key {
		root.left = deleteKey(root.left, key)
	} else if key > root.key {
		root.right = deleteKey(root.right, key)
	} else {
		if root.left == nil {
			g_size -= 1
			return root.right
		}
		if root.right == nil {
			g_size -= 1
			return root.left
		}
		root.key = minKey(root.right)
		root.right = deleteKey(root.right, root.key)
	}
	updateHeight(root)
	bal := balance(root)
	if bal > 1 {
		if balance(root.left) < 0 {
			root.left = rotateLeft(root.left)
		}
		return rotateRight(root)
	}
	if bal < -1 {
		if balance(root.right) > 0 {
			root.right = rotateRight(root.right)
		}
		return rotateLeft(root)
	}
	return root
}

func searchKey(root *node, key int64) bool {
	if root == nil {
		return false
	}
	g_steps += 1
	if key == root.key {
		return true
	}
	if key < root.key {
		return searchKey(root.left, key)
	}
	return searchKey(root.right, key)
}

func main() {
	var root *node
	var total int64
	for k := int64(0); k < N; k++ {
		root = insertKey(root, k)
	}
	total = (total*31 + height(root)) % MOD
	for k := int64(0); k < N; k++ {
		g_steps = 0
		found := searchKey(root, k)
		total = (total*31 + g_steps) % MOD
		if found {
			total = (total*31 + k) % MOD
		}
	}
	for k := int64(0); k < N; k += 2 {
		root = deleteKey(root, k)
	}
	total = (total*31 + height(root)) % MOD
	for k := int64(0); k < N; k++ {
		g_steps = 0
		found := searchKey(root, k)
		total = (total*31 + g_steps) % MOD
		if found {
			total = (total*31 + k) % MOD
		}
	}
	fmt.Println(g_size)
	fmt.Println(total)
}
