package main

import (
	"bufio"
	"fmt"
	"os"
	"sort"
	"strings"
)

func key(dna string, p, k int) uint64 {
	var code uint64
	for i := 0; i < k; i++ {
		var v uint64
		switch dna[p+i] {
		case 'C', 'c':
			v = 1
		case 'G', 'g':
			v = 2
		case 'T', 't':
			v = 3
		}
		code = code*4 + v
	}
	return code
}
func counts(dna string, k int) map[uint64]int {
	out := make(map[uint64]int)
	for frame := 0; frame < k; frame++ {
		for p := frame; p+k <= len(dna); p += k {
			out[key(dna, p, k)]++
		}
	}
	return out
}
func text(v uint64, k int) string {
	out := make([]byte, k)
	for i := k - 1; i >= 0; i-- {
		out[i] = "ACGT"[v%4]
		v >>= 2
	}
	return string(out)
}
func main() {
	scanner := bufio.NewScanner(os.Stdin)
	var input strings.Builder
	active := false
	for scanner.Scan() {
		line := scanner.Text()
		if strings.HasPrefix(line, ">") {
			if active {
				break
			}
			active = line == ">THREE" || strings.HasPrefix(line, ">THREE ") || strings.HasPrefix(line, ">THREE\t")
		} else if active {
			input.WriteString(line)
		}
	}
	dna := input.String()
	type row struct {
		key uint64
		n   int
	}
	for _, k := range []int{1, 2} {
		freq := counts(dna, k)
		rows := make([]row, 0, len(freq))
		for v, n := range freq {
			rows = append(rows, row{v, n})
		}
		sort.Slice(rows, func(i, j int) bool {
			if rows[i].n == rows[j].n {
				return rows[i].key < rows[j].key
			}
			return rows[i].n > rows[j].n
		})
		for _, r := range rows {
			fmt.Printf("%s %.3f\n", text(r.key, k), 100*float64(r.n)/float64(len(dna)-k+1))
		}
		fmt.Println()
	}
	for _, fragment := range []string{"GGT", "GGTA", "GGTATT", "GGTATTTTAATT", "GGTATTTTAATTTATAGT"} {
		fmt.Printf("%d\t%s\n", counts(dna, len(fragment))[key(fragment, 0, len(fragment))], fragment)
	}
}
