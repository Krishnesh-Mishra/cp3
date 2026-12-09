package main

import "fmt"

const N = 200000
const OPS = 300000
const MOD = 65521

type elem struct {
	id     int64
	parent *elem
	rank   int64
}

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func find(x0 *elem) *elem {
	x := x0
	for x.parent != x {
		x.parent = x.parent.parent
		x = x.parent
	}
	return x
}

func unite(a, b *elem) {
	ra := find(a)
	rb := find(b)
	if ra == rb {
		return
	}
	if ra.rank < rb.rank {
		ra, rb = rb, ra
	}
	rb.parent = ra
	if ra.rank == rb.rank {
		ra.rank += 1
	}
}

func main() {
	elems := make([]*elem, 0, N)
	for i := 0; i < N; i++ {
		node := &elem{id: int64(i)}
		node.parent = node
		elems = append(elems, node)
	}

	var r uint64 = 12345
	for op := 0; op < OPS; op++ {
		r = xsNext(r)
		a := r % N
		r = xsNext(r)
		b := r % N
		unite(elems[a], elems[b])
	}

	seen := make([]bool, N)
	var components int64
	var total int64
	for i := 0; i < N; i++ {
		root := find(elems[i])
		total = (total*31 + (root.id + 1)) % MOD
		if !seen[root.id] {
			seen[root.id] = true
			components += 1
		}
	}
	fmt.Println(components)
	fmt.Println(total)
}
