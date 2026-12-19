package main

import "fmt"

const VERTICES = 50000
const MOD = 65521

type Node struct {
	id      int64
	adj     []*Node
	visited bool
}

func main() {
	nodes := make([]*Node, 0, VERTICES)
	for i := int64(0); i < VERTICES; i++ {
		nodes = append(nodes, &Node{id: i})
	}

	for i := int64(0); i < VERTICES; i++ {
		a := nodes[i]
		targets := [4]int64{(i + 1) % VERTICES, (i*7 + 3) % VERTICES, (i*13 + 29) % VERTICES, (i*31 + 101) % VERTICES}
		for _, j := range targets {
			if j != i {
				b := nodes[j]
				a.adj = append(a.adj, b)
				b.adj = append(b.adj, a)
			}
		}
	}

	var total int64
	var visitedCount int64

	// BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
	{
		queue := []*Node{}
		root := nodes[0]
		root.visited = true
		queue = append(queue, root)
		qh := 0
		for qh < len(queue) {
			cur := queue[qh]
			total = (total*31 + (cur.id + 1)) % MOD
			visitedCount++
			for _, nb := range cur.adj {
				if !nb.visited {
					nb.visited = true
					queue = append(queue, nb)
				}
			}
			qh++
		}
	}

	for _, n := range nodes {
		n.visited = false
	}

	// Iterative DFS from nodes[0]: mark visited on push, fold on pop;
	// neighbours are pushed in adj order, so they pop in reverse.
	{
		stack := []*Node{}
		root := nodes[0]
		root.visited = true
		stack = append(stack, root)
		for len(stack) > 0 {
			cur := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			total = (total*31 + (cur.id + 1)) % MOD
			visitedCount++
			for _, nb := range cur.adj {
				if !nb.visited {
					nb.visited = true
					stack = append(stack, nb)
				}
			}
		}
	}
	_ = visitedCount

	fmt.Println(VERTICES)
	fmt.Println(total)
}
