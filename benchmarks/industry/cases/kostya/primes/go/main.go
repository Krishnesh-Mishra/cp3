package main

import (
	"fmt"
	"os"
	"strconv"
	"strings"
)

func sieve(limit int) []int {
	mark := make([]byte, limit+1)
	for x := 1; x*x < limit; x++ {
		for y := 1; y*y < limit; y++ {
			xx, yy := x*x, y*y
			n := 4*xx + yy
			if n <= limit && (n%12 == 1 || n%12 == 5) {
				mark[n] ^= 1
			}
			n = 3*xx + yy
			if n <= limit && n%12 == 7 {
				mark[n] ^= 1
			}
			n = 3*xx - yy
			if x > y && n <= limit && n%12 == 11 {
				mark[n] ^= 1
			}
		}
	}
	for p := 5; p*p < limit; p++ {
		if mark[p] != 0 {
			for n := p * p; n < limit; n += p * p {
				mark[n] = 0
			}
		}
	}
	out := []int{2, 3}
	for p := 5; p <= limit; p++ {
		if mark[p] != 0 {
			out = append(out, p)
		}
	}
	return out
}

type node struct {
	edges [10]int
	value int
}

func find(limit, prefix int) []int {
	trie := []node{{}}
	for _, p := range sieve(limit) {
		at := 0
		for _, c := range strconv.Itoa(p) {
			d := int(c - '0')
			child := trie[at].edges[d]
			if child == 0 {
				child = len(trie)
				trie[at].edges[d] = child
				trie = append(trie, node{})
			}
			at = child
		}
		trie[at].value = p
	}
	at := 0
	for _, c := range strconv.Itoa(prefix) {
		at = trie[at].edges[int(c-'0')]
		if at == 0 {
			return nil
		}
	}
	queue, out := []int{at}, []int{}
	for head := 0; head < len(queue); head++ {
		n := trie[queue[head]]
		if n.value != 0 {
			out = append(out, n.value)
		}
		for _, child := range n.edges {
			if child != 0 {
				queue = append(queue, child)
			}
		}
	}
	return out
}
func main() {
	if fmt.Sprint(find(100, 2)) != "[2 23 29]" {
		panic("self-test")
	}
	limit, _ := strconv.Atoi(os.Args[1])
	prefix, _ := strconv.Atoi(os.Args[2])
	phase := os.Getenv("CP3_KOSTYA_PHASE") != ""
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:start")
	}
	hits := find(limit, prefix)
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:stop")
	}
	parts := []string{}
	for _, v := range hits {
		parts = append(parts, strconv.Itoa(v))
	}
	fmt.Printf("[%s]\n", strings.Join(parts, ", "))
}
