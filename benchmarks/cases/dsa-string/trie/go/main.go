package main

import "fmt"

const WORDS = 50000
const LEN = 8
const MOD = 65521

type node struct {
	ch       int64
	child    *node
	sibling  *node
	terminal bool
}

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func findChild(start *node, code int64) *node {
	cur := start
	for cur != nil {
		if cur.ch == code {
			return cur
		}
		cur = cur.sibling
	}
	return nil
}

func appendChild(parent *node, n *node) {
	if parent.child == nil {
		parent.child = n
		return
	}
	cur := parent.child
	for cur.sibling != nil {
		cur = cur.sibling
	}
	cur.sibling = n
}

func main() {
	root := &node{ch: -1, child: nil, sibling: nil, terminal: false}
	var nodeCount int64

	r := uint64(12345)
	for w := 0; w < WORDS; w++ {
		cur := root
		finalNode := root
		for p := 0; p < LEN; p++ {
			r = xsNext(r)
			code := int64(r % 26)
			found := findChild(cur.child, code)
			if found != nil {
				cur = found
			} else {
				n := &node{ch: code, child: nil, sibling: nil, terminal: false}
				nodeCount++
				appendChild(cur, n)
				cur = n
			}
			finalNode = cur
		}
		finalNode.terminal = true
	}

	var total int64

	r = 12345
	for w := 0; w < WORDS; w++ {
		cur := root
		alive := true
		var lastCode int64
		for p := 0; p < LEN; p++ {
			r = xsNext(r)
			code := int64(r % 26)
			lastCode = code
			if alive {
				found := findChild(cur.child, code)
				if found != nil {
					cur = found
				} else {
					alive = false
				}
			}
		}
		foundWord := alive && cur.terminal
		if foundWord {
			total = (total*31 + 1) % MOD
		} else {
			total = (total * 31) % MOD
		}
		total = (total*31 + lastCode) % MOD
	}

	r = 12345
	for w := 0; w < WORDS; w++ {
		cur := root
		alive := true
		var lastCode int64
		for p := 0; p < LEN; p++ {
			r = xsNext(r)
			code := int64(r % 26)
			if p == LEN-1 {
				code = (code + 1) % 26
			}
			lastCode = code
			if alive {
				found := findChild(cur.child, code)
				if found != nil {
					cur = found
				} else {
					alive = false
				}
			}
		}
		foundWord := alive && cur.terminal
		if foundWord {
			total = (total*31 + 1) % MOD
		} else {
			total = (total * 31) % MOD
		}
		total = (total*31 + lastCode) % MOD
	}

	fmt.Println(nodeCount)
	fmt.Println(total)
}
