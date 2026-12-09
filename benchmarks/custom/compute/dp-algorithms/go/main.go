package main

import "fmt"

const MOD int64 = 65521

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func main() {
	var total int64

	// Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
	{
		const WA int64 = 701
		var r uint64 = 555
		sa := make([]int64, 700)
		for i := int64(0); i < 700; i++ {
			r = xsNext(r)
			sa[i] = int64(r % 20)
		}
		ta := make([]int64, 700)
		for i := int64(0); i < 700; i++ {
			r = xsNext(r)
			ta[i] = int64(r % 20)
		}
		dpA := make([]int64, WA*WA)
		for i := int64(1); i < WA; i++ {
			for j := int64(1); j < WA; j++ {
				if sa[i-1] == ta[j-1] {
					dpA[i*WA+j] = dpA[(i-1)*WA+(j-1)] + 1
				} else {
					best := dpA[(i-1)*WA+j]
					left := dpA[i*WA+(j-1)]
					if left > best {
						best = left
					}
					dpA[i*WA+j] = best
				}
			}
		}
		total = (total*31 + dpA[700*WA+700]) % MOD
	}

	// Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
	{
		const WB int64 = 401
		var r uint64 = 555
		ea := make([]int64, 400)
		for i := int64(0); i < 400; i++ {
			r = xsNext(r)
			ea[i] = int64(r % 26)
		}
		eb := make([]int64, 400)
		for i := int64(0); i < 400; i++ {
			r = xsNext(r)
			eb[i] = int64(r % 26)
		}
		dpB := make([]int64, WB*WB)
		for i := int64(0); i < WB; i++ {
			dpB[i*WB+0] = i
		}
		for j := int64(0); j < WB; j++ {
			dpB[0*WB+j] = j
		}
		for i := int64(1); i < WB; i++ {
			for j := int64(1); j < WB; j++ {
				var cost int64 = 1
				if ea[i-1] == eb[j-1] {
					cost = 0
				}
				best := dpB[(i-1)*WB+j] + 1
				ins := dpB[i*WB+(j-1)] + 1
				if ins < best {
					best = ins
				}
				sub := dpB[(i-1)*WB+(j-1)] + cost
				if sub < best {
					best = sub
				}
				dpB[i*WB+j] = best
			}
		}
		total = (total*31 + dpB[400*WB+400]) % MOD
	}

	// Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
	{
		const WC int64 = 3001
		var r uint64 = 555
		weights := make([]int64, 300)
		values := make([]int64, 300)
		for i := int64(0); i < 300; i++ {
			r = xsNext(r)
			weights[i] = 1 + int64(r%50)
			r = xsNext(r)
			values[i] = 1 + int64(r%100)
		}
		dpC := make([]int64, 301*WC)
		for i := int64(1); i < 301; i++ {
			wi := weights[i-1]
			vi := values[i-1]
			for cap := int64(0); cap < WC; cap++ {
				if wi <= cap {
					best := dpC[(i-1)*WC+cap]
					take := dpC[(i-1)*WC+(cap-wi)] + vi
					if take > best {
						best = take
					}
					dpC[i*WC+cap] = best
				} else {
					dpC[i*WC+cap] = dpC[(i-1)*WC+cap]
				}
			}
		}
		total = (total*31 + dpC[300*WC+3000]) % MOD
	}

	// Phase D: Floyd-Warshall, N = 110, flat N x N table.
	{
		const N int64 = 110
		const INF int64 = 1000000000
		var r uint64 = 555
		dist := make([]int64, N*N)
		for idx := range dist {
			dist[idx] = INF
		}
		for i := int64(0); i < N; i++ {
			dist[i*N+i] = 0
		}
		for i := int64(0); i < N; i++ {
			targets := [3]int64{(i + 1) % N, (i*7 + 3) % N, (i*13 + 29) % N}
			for _, j := range targets {
				if j != i {
					r = xsNext(r)
					w := 1 + int64(r%97)
					if w < dist[i*N+j] {
						dist[i*N+j] = w
					}
				}
			}
		}
		for k := int64(0); k < N; k++ {
			for i := int64(0); i < N; i++ {
				for j := int64(0); j < N; j++ {
					cand := dist[i*N+k] + dist[k*N+j]
					if cand < dist[i*N+j] {
						dist[i*N+j] = cand
					}
				}
			}
		}
		for i := int64(0); i < N; i++ {
			total = (total*31 + (dist[i] % MOD)) % MOD
		}
	}

	fmt.Println(4)
	fmt.Println(total)
}
