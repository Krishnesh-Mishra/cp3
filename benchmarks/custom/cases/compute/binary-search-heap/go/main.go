package main

import "fmt"

const SORTED_N = 500000
const SEARCHES = 200000
const HEAP_N = 200000
const VERTICES = 20000
const MOD = 65521
const INF = 1000000000

func xs_next(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

// Hand-written 0-indexed max-heap over a plain slice: parent (i-1)/2,
// children 2i+1 and 2i+2. The slice length is the heap size, so the
// push/pop helpers return the (possibly reallocated) slice.
func heapPushMax(heap []int64, v int64) []int64 {
	heap = append(heap, v)
	i := len(heap) - 1
	for i > 0 {
		p := (i - 1) / 2
		if heap[p] >= heap[i] {
			break
		}
		t := heap[p]
		heap[p] = heap[i]
		heap[i] = t
		i = p
	}
	return heap
}

func heapPopMax(heap []int64) (int64, []int64) {
	result := heap[0]
	last := heap[len(heap)-1]
	heap = heap[:len(heap)-1]
	if len(heap) > 0 {
		heap[0] = last
		i := 0
		for {
			left := 2*i + 1
			right := 2*i + 2
			largest := i
			if left < len(heap) && heap[left] > heap[largest] {
				largest = left
			}
			if right < len(heap) && heap[right] > heap[largest] {
				largest = right
			}
			if largest == i {
				break
			}
			t := heap[i]
			heap[i] = heap[largest]
			heap[largest] = t
			i = largest
		}
	}
	return result, heap
}

// Hand-written min-heap of (dist, node) pairs in two parallel slices,
// compared by dist first and then by node id.
func pqLess(hd []int64, hn []int64, a int, b int) bool {
	if hd[a] != hd[b] {
		return hd[a] < hd[b]
	}
	return hn[a] < hn[b]
}

func pqPushMin(hd []int64, hn []int64, d int64, u int64) ([]int64, []int64) {
	hd = append(hd, d)
	hn = append(hn, u)
	i := len(hd) - 1
	for i > 0 {
		p := (i - 1) / 2
		if !pqLess(hd, hn, i, p) {
			break
		}
		td := hd[p]
		hd[p] = hd[i]
		hd[i] = td
		tn := hn[p]
		hn[p] = hn[i]
		hn[i] = tn
		i = p
	}
	return hd, hn
}

func pqPopMin(hd []int64, hn []int64) (int64, int64, []int64, []int64) {
	resultD := hd[0]
	resultN := hn[0]
	lastD := hd[len(hd)-1]
	lastN := hn[len(hn)-1]
	hd = hd[:len(hd)-1]
	hn = hn[:len(hn)-1]
	if len(hd) > 0 {
		hd[0] = lastD
		hn[0] = lastN
		i := 0
		for {
			left := 2*i + 1
			right := 2*i + 2
			smallest := i
			if left < len(hd) && pqLess(hd, hn, left, smallest) {
				smallest = left
			}
			if right < len(hd) && pqLess(hd, hn, right, smallest) {
				smallest = right
			}
			if smallest == i {
				break
			}
			td := hd[i]
			hd[i] = hd[smallest]
			hd[smallest] = td
			tn := hn[i]
			hn[i] = hn[smallest]
			hn[smallest] = tn
			i = smallest
		}
	}
	return resultD, resultN, hd, hn
}

func main() {
	// Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
	// over the xorshift64 stream seeded with 777.
	arr := make([]int64, SORTED_N)
	for i := 0; i < SORTED_N; i++ {
		arr[i] = int64(i) * 2
	}
	var total int64
	state := uint64(777)
	for s := 0; s < SEARCHES; s++ {
		state = xs_next(state)
		target := int64(state % 1000000)
		lo := int64(0)
		hi := int64(SORTED_N - 1)
		found := int64(-1)
		for lo <= hi {
			mid := (lo + hi) / 2
			mv := arr[mid]
			if mv == target {
				found = mid
				break
			} else if mv < target {
				lo = mid + 1
			} else {
				hi = mid - 1
			}
		}
		total = (total*31 + (found + 1)) % MOD
	}

	// Phase 2: continue the same stream; push 200000 values into the
	// hand max-heap, then pop them all in descending order.
	var heap []int64
	for h := 0; h < HEAP_N; h++ {
		state = xs_next(state)
		heap = heapPushMax(heap, int64(state%1000000))
	}
	for h := 0; h < HEAP_N; h++ {
		var v int64
		v, heap = heapPopMax(heap)
		total = (total*31 + (v % MOD)) % MOD
	}

	// Phase 3: directed graph built from a fresh stream seeded with
	// 4242, then Dijkstra from node 0 driven by the hand min-heap.
	adjTo := make([][]int64, VERTICES)
	adjW := make([][]int64, VERTICES)
	for i := 0; i < VERTICES; i++ {
		adjTo[i] = make([]int64, 0, 4)
		adjW[i] = make([]int64, 0, 4)
	}
	gs := uint64(4242)
	for i := 0; i < VERTICES; i++ {
		targets := [4]int64{int64((i + 1) % VERTICES), int64((i*7 + 3) % VERTICES),
			int64((i*13 + 29) % VERTICES), int64((i*31 + 101) % VERTICES)}
		for t := 0; t < 4; t++ {
			j := targets[t]
			if j != int64(i) {
				gs = xs_next(gs)
				w := int64(1) + int64(gs%97)
				adjTo[i] = append(adjTo[i], j)
				adjW[i] = append(adjW[i], w)
			}
		}
	}

	dist := make([]int64, VERTICES)
	for i := 0; i < VERTICES; i++ {
		dist[i] = INF
	}
	dist[0] = 0
	visited := make([]bool, VERTICES)

	var pqD []int64
	var pqN []int64
	pqD, pqN = pqPushMin(pqD, pqN, 0, 0)
	for len(pqD) > 0 {
		var d int64
		var u int64
		d, u, pqD, pqN = pqPopMin(pqD, pqN)
		if d > dist[u] || visited[u] {
			continue
		}
		visited[u] = true
		total = (total*31 + (d % MOD)) % MOD
		tos := adjTo[u]
		ws := adjW[u]
		for k := 0; k < len(tos); k++ {
			v := tos[k]
			nd := d + ws[k]
			if nd < dist[v] {
				dist[v] = nd
				pqD, pqN = pqPushMin(pqD, pqN, nd, v)
			}
		}
	}

	fmt.Println(VERTICES)
	fmt.Println(total)
}
