package main

import "fmt"

const NODES = 500000
const PASSES = 4
const MOD = 65521

type node struct {
	value int32
	next  *node
}

func build() *node {
	var head, tail *node
	for i := 0; i < NODES; i++ {
		n := &node{value: int32(((i*31 + 7) % 10007) + 1)}
		if tail == nil {
			head = n
		} else {
			tail.next = n
		}
		tail = n
	}
	return head
}

func fold(head *node) int32 {
	var hash int32
	cur := head
	for cur != nil {
		hash = (hash*31 + cur.value) % MOD
		cur = cur.next
	}
	return hash
}

func reverse(head *node) *node {
	var prev *node
	cur := head
	for cur != nil {
		next := cur.next
		cur.next = prev
		prev = cur
		cur = next
	}
	return prev
}

func main() {
	head := build()
	var total int32
	for pass := 0; pass < PASSES; pass++ {
		total = (total*31 + fold(head)) % MOD
		head = reverse(head)
		total = (total*31 + fold(head)) % MOD
	}
	fmt.Println(NODES)
	fmt.Println(total)
}
