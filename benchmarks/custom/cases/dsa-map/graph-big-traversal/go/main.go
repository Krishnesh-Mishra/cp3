package main

import "fmt"

const VERTICES = 200000
const MOD = 65521

func main() {
	adj := make([][]int64, VERTICES)
	for i := int64(0); i < VERTICES; i++ {
		adj[i] = []int64{}
	}
	visited := make([]bool, VERTICES)

	// Undirected edges, appended in the same order in every entry.
	for i := int64(0); i < VERTICES; i++ {
		targets := [5]int64{(i + 1) % VERTICES, (i*3 + 7) % VERTICES, (i*7 + 3) % VERTICES, (i*13 + 29) % VERTICES, (i*31 + 101) % VERTICES}
		for _, j := range targets {
			if j != i {
				adj[i] = append(adj[i], j)
				adj[j] = append(adj[j], i)
			}
		}
	}

	var total int64
	var visitedCount int64

	// BFS from 0: mark visited when enqueued, fold when dequeued.
	{
		queue := []int64{}
		visited[0] = true
		queue = append(queue, 0)
		qh := 0
		for qh < len(queue) {
			cur := queue[qh]
			total = (total*31 + (cur + 1)) % MOD
			visitedCount++
			for _, nb := range adj[cur] {
				if !visited[nb] {
					visited[nb] = true
					queue = append(queue, nb)
				}
			}
			qh++
		}
	}

	for i := int64(0); i < VERTICES; i++ {
		visited[i] = false
	}

	// Iterative DFS from 0: mark visited on push, fold on pop;
	// neighbours are pushed in adj order, so they pop in reverse.
	{
		stack := []int64{}
		visited[0] = true
		stack = append(stack, 0)
		for len(stack) > 0 {
			cur := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			total = (total*31 + (cur + 1)) % MOD
			visitedCount++
			for _, nb := range adj[cur] {
				if !visited[nb] {
					visited[nb] = true
					stack = append(stack, nb)
				}
			}
		}
	}

	for i := int64(0); i < VERTICES; i++ {
		visited[i] = false
	}

	// Components pass: BFS (same queue discipline, no folding) from every
	// unvisited start node; fold the component count once at the end.
	var components int64
	for s := int64(0); s < VERTICES; s++ {
		if !visited[s] {
			components++
			queue := []int64{}
			visited[s] = true
			queue = append(queue, s)
			qh := 0
			for qh < len(queue) {
				cur := queue[qh]
				for _, nb := range adj[cur] {
					if !visited[nb] {
						visited[nb] = true
						queue = append(queue, nb)
					}
				}
				qh++
			}
		}
	}
	total = (total*31 + components) % MOD
	_ = visitedCount

	fmt.Println(VERTICES)
	fmt.Println(total)
}
