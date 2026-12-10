// embedding-cosine-search (go entry) -- cosine top-10 search over a
// synthetic integer corpus. Build: go build -o embedding-cosine-search.exe main.go
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>27)%32)-16 stored as float64, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.

package main

import (
	"fmt"
	"math"
)

const (
	dim  = 128
	n    = 8000
	q    = 8
	topk = 10
	mod  = int64(1000000007)
)

func main() {
	corpus := make([]float64, n*dim)
	queries := make([]float64, q*dim)
	corpusNorms := make([]int64, n)
	queryNorms := make([]int64, q)

	var state uint32 = 424242
	for v := 0; v < n; v++ {
		var normSq int64
		for d := 0; d < dim; d++ {
			state = state*1664525 + 1013904223
			c := int64((state>>27)%32) - 16
			corpus[v*dim+d] = float64(c)
			normSq += c * c
		}
		corpusNorms[v] = normSq
	}
	for qi := 0; qi < q; qi++ {
		var normSq int64
		for d := 0; d < dim; d++ {
			state = state*1664525 + 1013904223
			c := int64((state>>27)%32) - 16
			queries[qi*dim+d] = float64(c)
			normSq += c * c
		}
		queryNorms[qi] = normSq
	}

	var h int64
	for qi := 0; qi < q; qi++ {
		var topIdx [topk]int64
		var topScore [topk]float64
		for r := 0; r < topk; r++ {
			topIdx[r] = -1
		}
		count := 0
		for idx := 0; idx < n; idx++ {
			dot := 0.0
			for d := 0; d < dim; d++ {
				dot += corpus[idx*dim+d] * queries[qi*dim+d]
			}
			score := dot / math.Sqrt(float64(corpusNorms[idx]*queryNorms[qi]))
			pos := count
			for p := 0; p < count; p++ {
				if score > topScore[p] || (score == topScore[p] && int64(idx) < topIdx[p]) {
					pos = p
					break
				}
			}
			if pos < topk {
				upper := topk - 1
				if count < topk {
					upper = count
				}
				for p := upper; p > pos; p-- {
					topIdx[p] = topIdx[p-1]
					topScore[p] = topScore[p-1]
				}
				topIdx[pos] = int64(idx)
				topScore[pos] = score
				if count < topk {
					count++
				}
			}
		}
		for r := 0; r < topk; r++ {
			h = (h*31 + topIdx[r]) % mod
		}
	}

	fmt.Println(h)
}
