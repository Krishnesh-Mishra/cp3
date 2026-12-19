package main

import "fmt"

const RINGS = 250
const NODES = 2000
const STEPS = 3*NODES + 7
const MOD = 65521

type node struct {
	id   int64
	val  int64
	next *node
}

func build(ring int64) *node {
	firstID := ring * NODES
	head := &node{id: firstID, val: firstID % 97}
	tail := head
	for pos := int64(1); pos < NODES; pos++ {
		id := ring*NODES + pos
		n := &node{id: id, val: id % 97}
		tail.next = n
		tail = n
	}
	tail.next = head
	return head
}

func walk(head *node, total int64) int64 {
	cur := head
	for step := int64(0); step < STEPS; step++ {
		total = (total + cur.val) % MOD
		cur = cur.next
	}
	return total
}

func main() {
	var slot *node
	var total int64
	var steps int64
	for ring := int64(0); ring < RINGS; ring++ {
		slot = build(ring)
		total = walk(slot, total)
		steps += STEPS
		slot = nil
	}
	fmt.Println(total)
	fmt.Println(steps)
}
