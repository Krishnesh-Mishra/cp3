package main

// string-builder -- hand-written Builder over a growable code array:
// appends 100000 pieces of 6 codes each (a letter code and five digit
// codes from an xorshift64 stream seeded with 2468), folding a
// snapshot every 10000 pieces and the full buffer at the end, then
// rebuilds the first 1000 pieces by hand copying into a fresh array
// each step (quadratic concat) and folds that too. Codes are stored
// as ints; no string type is involved.

import "fmt"

const SEED = 2468
const PIECES = 100000
const SNAP_EVERY = 10000
const CONCAT_PIECES = 1000
const MOD = 65521

type Builder struct {
	buf []int64
}

func (b *Builder) appendCode(code int64) {
	b.buf = append(b.buf, code)
}

func (b *Builder) appendPiece(piece []int64) {
	for _, code := range piece {
		b.appendCode(code)
	}
}

func (b *Builder) toCodes() []int64 {
	return b.buf
}

func xsNext(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

// Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
func foldRange(codes []int64, lo int64, hi int64) int64 {
	var hash int64
	for i := lo; i < hi; i++ {
		hash = (hash*31 + codes[i]) % MOD
	}
	return hash
}

func main() {
	var total int64
	var state uint64 = SEED
	b := &Builder{}
	for p := int64(0); p < PIECES; p++ {
		piece := []int64{}
		state = xsNext(state)
		piece = append(piece, 97+int64(state%26))
		for k := 0; k < 5; k++ {
			state = xsNext(state)
			piece = append(piece, 48+int64(state%10))
		}
		b.appendPiece(piece)
		if (p+1)%SNAP_EVERY == 0 {
			snapshot := b.toCodes()
			snapLen := int64(len(snapshot))
			total = (total*31 + (snapLen % MOD)) % MOD
			total = (total*31 + foldRange(snapshot, snapLen-16, snapLen)) % MOD
		}
	}

	finalLen := int64(len(b.toCodes()))
	total = (total*31 + (finalLen % MOD)) % MOD
	total = (total*31 + foldRange(b.toCodes(), 0, finalLen)) % MOD

	// Concat phase: regenerate the same stream from the seed and
	// rebuild its first CONCAT_PIECES pieces by hand-copying into a
	// fresh array each step.
	state = SEED
	s := []int64{}
	for q := int64(0); q < CONCAT_PIECES; q++ {
		piece := []int64{}
		state = xsNext(state)
		piece = append(piece, 97+int64(state%26))
		for k := 0; k < 5; k++ {
			state = xsNext(state)
			piece = append(piece, 48+int64(state%10))
		}
		t := []int64{}
		for _, code := range s {
			t = append(t, code)
		}
		for _, code := range piece {
			t = append(t, code)
		}
		s = t
	}

	concatLen := int64(len(s))
	total = (total*31 + (concatLen % MOD)) % MOD
	total = (total*31 + foldRange(s, 0, concatLen)) % MOD

	fmt.Println(finalLen)
	fmt.Println(total)
}
