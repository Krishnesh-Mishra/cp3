package main

import "fmt"

const TEXT_BYTES = 300000
const MERGES = 64
const MOD = 1000003

var WORDS = []string{
	"time", "year", "work", "home", "over", "under", "river", "stone",
	"forest", "mountain", "garden", "silver", "golden", "winter",
	"summer", "spring", "autumn", "morning", "evening", "window",
	"village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
	"thunder", "lightning", "rainbow", "sunshine", "moonlight",
	"starlight", "firefly", "butterfly", "dragonfly", "ladybug",
	"grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
	"unicorn", "griffin", "wizard", "knight", "warrior", "healer",
	"archer", "rogue", "bard", "monk", "priest", "temple", "castle",
	"tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
	"island", "lagoon",
}

func lcgNext(state uint32) uint32 {
	return state*1664525 + 1013904223
}

func main() {
	// Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the
	// byte length reaches TEXT_BYTES (the final word may overshoot).
	var state uint32 = 4242
	text := make([]int64, 0, TEXT_BYTES+16)
	for int64(len(text)) < TEXT_BYTES {
		state = lcgNext(state)
		word := WORDS[state%64]
		for j := 0; j < len(word); j++ {
			text = append(text, int64(word[j]))
		}
		text = append(text, 32)
	}

	// Fixed merge table: LCG32 seed 777 picks a word, then a position
	// inside it; the pair is the two bytes at that position. Rank r
	// creates token id 256 + r. (See README for why this differs from
	// the naive next() % (256 + r) draw.)
	state = 777
	pairA := make([]int64, 0, MERGES)
	pairB := make([]int64, 0, MERGES)
	for r := 0; r < MERGES; r++ {
		state = lcgNext(state)
		word := WORDS[state%64]
		state = lcgNext(state)
		pos := int(state % uint32(len(word)-1))
		pairA = append(pairA, int64(word[pos]))
		pairB = append(pairB, int64(word[pos+1]))
	}

	// Encode: token ids start as the text bytes; one left-to-right pass
	// per rank merges every non-overlapping occurrence of the pair.
	toks := make([]int64, len(text))
	copy(toks, text)
	var mergedTotal int64
	for r := 0; r < MERGES; r++ {
		a := pairA[r]
		b := pairB[r]
		newID := int64(256 + r)
		out := make([]int64, 0, len(toks))
		n := int64(len(toks))
		var i int64
		for i < n {
			if i+1 < n && toks[i] == a && toks[i+1] == b {
				out = append(out, newID)
				i += 2
				mergedTotal++
			} else {
				out = append(out, toks[i])
				i++
			}
		}
		toks = out
	}

	// Fold the encoded ids.
	var h int64
	for _, tok := range toks {
		h = (h*31 + tok) % MOD
	}

	// Decode by iterative expansion over an explicit stack, then fold
	// both byte sequences and compare them (and the bytes themselves).
	decoded := make([]int64, 0, len(text))
	stack := make([]int64, 2*len(toks)+64)
	sp := 0
	for _, tok := range toks {
		stack[sp] = tok
		sp++
		for sp > 0 {
			sp--
			x := stack[sp]
			if x < 256 {
				decoded = append(decoded, x)
			} else {
				stack[sp] = pairB[x-256]
				sp++
				stack[sp] = pairA[x-256]
				sp++
			}
		}
	}

	decodedMatch := int64(1)
	var hText int64
	var hDecoded int64
	if len(decoded) != len(text) {
		decodedMatch = 0
	} else {
		for i := range text {
			hText = (hText*31 + text[i]) % MOD
			hDecoded = (hDecoded*31 + decoded[i]) % MOD
			if text[i] != decoded[i] {
				decodedMatch = 0
			}
		}
		if hText != hDecoded {
			decodedMatch = 0
		}
	}

	fmt.Println(len(toks))
	fmt.Println(h)
	fmt.Println(mergedTotal)
	fmt.Println(decodedMatch)
}
