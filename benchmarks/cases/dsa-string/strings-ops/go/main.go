package main

import "fmt"

const WORDS = 20000
const MOD = 65521

func xs_next(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

// Uniform representation: the text is an i64 code array (one code per
// character), built word by word with a single space code 32 between
// words. No string is ever materialised; split/join/replace/indexOf
// below are hand-written loops over these code arrays.
func build() []int64 {
	var r uint64 = 12345
	var text []int64
	for w := int64(0); w < WORDS; w++ {
		if w > 0 {
			text = append(text, 32)
		}
		r = xs_next(r)
		ln := int64(3 + r%8)
		for j := int64(0); j < ln; j++ {
			r = xs_next(r)
			text = append(text, int64(97+r%26))
		}
	}
	return text
}

func main() {
	text := build()
	var total int64

	// split: hand scan on space code 32; parts are the maximal runs
	// between spaces (single spaces, so no empty parts). Record each
	// part's start/length and fold len, first code, last code.
	var starts []int64
	var lens []int64
	n := int64(len(text))
	var i int64 = 0
	for i < n {
		if text[i] == 32 {
			i++
			continue
		}
		start := i
		for i < n && text[i] != 32 {
			i++
		}
		ln := i - start
		starts = append(starts, start)
		lens = append(lens, ln)
		total = (total*31 + ln) % MOD
		total = (total*31 + text[start]) % MOD
		total = (total*31 + text[start+ln-1]) % MOD
	}
	parts := int64(len(starts))

	// join: hand copy of the parts into a new code array with '-'
	// code 45 between parts; fold the joined length, then every code.
	var joined []int64
	for p := int64(0); p < parts; p++ {
		if p > 0 {
			joined = append(joined, 45)
		}
		for k := int64(0); k < lens[p]; k++ {
			joined = append(joined, text[starts[p]+k])
		}
	}
	total = (total*31 + int64(len(joined))) % MOD
	for _, c := range joined {
		total = (total*31 + c) % MOD
	}

	// indexOf on the ORIGINAL text array: hand search for the pattern
	// codes [116, 104, 101] ("the"), counting overlapping occurrences.
	// Fold the first index (-1 folds as 0), then the count.
	var first int64 = -1
	var count int64 = 0
	i = 0
	for i+3 <= n {
		if text[i] == 116 && text[i+1] == 104 && text[i+2] == 101 {
			if first == -1 {
				first = i
			}
			count++
		}
		i++
	}
	foldFirst := first
	if foldFirst < 0 {
		foldFirst = 0
	}
	total = (total*31 + foldFirst) % MOD
	total = (total*31 + count) % MOD

	// replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
	// array in place, counting replacements; fold the count, then roll
	// every code of the replaced array into the total.
	var repl int64 = 0
	for j := range joined {
		if joined[j] == 101 {
			joined[j] = 69
			repl++
		}
	}
	total = (total*31 + repl) % MOD
	for _, c := range joined {
		total = (total*31 + c) % MOD
	}

	fmt.Println(parts)
	fmt.Println(total)
}
