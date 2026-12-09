package main

import "fmt"

const N = 100000
const MAXLVL = 12
const MOD = 65521

type node struct {
	key     int64
	forward []*node
}

var head = &node{key: -1, forward: make([]*node, MAXLVL)}
var size int64
var total int64

func levelOf(key int64) int {
	z := uint64(key+1)*2654435761 % 4294967296
	level := 1
	for z >= 2147483648 && level < MAXLVL {
		level++
		z = (z << 1) % 4294967296
	}
	return level
}

func descent(key int64, update []*node) {
	cur := head
	for lvl := MAXLVL - 1; lvl >= 0; lvl-- {
		for cur.forward[lvl] != nil && cur.forward[lvl].key < key {
			cur = cur.forward[lvl]
		}
		update[lvl] = cur
	}
}

func insert(key int64) {
	update := make([]*node, MAXLVL)
	descent(key, update)
	lev := levelOf(key)
	node := &node{key: key, forward: make([]*node, lev)}
	for lvl := 0; lvl < lev; lvl++ {
		node.forward[lvl] = update[lvl].forward[lvl]
		update[lvl].forward[lvl] = node
	}
	size++
}

func remove(key int64) {
	update := make([]*node, MAXLVL)
	descent(key, update)
	found := update[0].forward[0]
	if found != nil && found.key == key {
		lev := levelOf(key)
		for lvl := 0; lvl < lev; lvl++ {
			update[lvl].forward[lvl] = found.forward[lvl]
		}
		size--
	}
}

func search(key int64) {
	cur := head
	var steps int64
	for lvl := MAXLVL - 1; lvl >= 0; lvl-- {
		for cur.forward[lvl] != nil && cur.forward[lvl].key <= key {
			cur = cur.forward[lvl]
			steps++
		}
	}
	total = (total*31 + steps) % MOD
	if cur.key == key {
		total = (total*31 + 1) % MOD
	}
}

func main() {
	for key := int64(0); key < N; key++ {
		insert(key)
	}
	for key := int64(0); key < N; key++ {
		search(key)
	}
	for key := int64(0); key < N; key += 2 {
		remove(key)
	}
	for key := int64(0); key < N; key++ {
		search(key)
	}
	fmt.Println(size)
	fmt.Println(total)
}
