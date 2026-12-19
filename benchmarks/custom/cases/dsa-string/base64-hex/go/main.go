// base64-hex (go entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere.
//
// Build:  go build -o base64-hex.exe main.go
// Run:    base64-hex.exe

package main

import "fmt"

const length = 300003
const mod = 65521
const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"

func xsNext(x uint64) uint64 {
	x ^= x << 13
	x ^= x >> 7
	x ^= x << 17
	return x
}

func main() {
	bytes := make([]int64, 0, length)
	state := uint64(11223)
	for i := 0; i < length; i++ {
		state = xsNext(state)
		bytes = append(bytes, int64(state%256))
	}

	var total int64

	// Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
	// table[d]. Fold each digit value (hi, then lo) itself, 0..15.
	for i := 0; i < length; i++ {
		b := bytes[i]
		hi := b / 16
		lo := b % 16
		total = (total*31 + hi) % mod
		total = (total*31 + lo) % mod
	}

	// Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
	// in order; LEN is divisible by 3, so there are no '=' pads here.
	for i := 0; i < length; i += 3 {
		b0 := bytes[i]
		b1 := bytes[i+1]
		b2 := bytes[i+2]
		n := (b0 << 16) | (b1 << 8) | b2
		idx0 := (n >> 18) & 63
		idx1 := (n >> 12) & 63
		idx2 := (n >> 6) & 63
		idx3 := n & 63
		total = (total*31 + int64(alphabet[idx0])) % mod
		total = (total*31 + int64(alphabet[idx1])) % mod
		total = (total*31 + int64(alphabet[idx2])) % mod
		total = (total*31 + int64(alphabet[idx3])) % mod
	}

	// Phase 3: tail padding. Missing bytes are zero for the index
	// computation; pad positions fold '=' (61) instead of a code.
	{
		n1 := int64(200 << 16)
		t0 := (n1 >> 18) & 63
		t1 := (n1 >> 12) & 63
		total = (total*31 + int64(alphabet[t0])) % mod
		total = (total*31 + int64(alphabet[t1])) % mod
		total = (total*31 + 61) % mod
		total = (total*31 + 61) % mod
	}
	{
		n2 := int64((200 << 16) | (201 << 8))
		t0 := (n2 >> 18) & 63
		t1 := (n2 >> 12) & 63
		t2 := (n2 >> 6) & 63
		total = (total*31 + int64(alphabet[t0])) % mod
		total = (total*31 + int64(alphabet[t1])) % mod
		total = (total*31 + int64(alphabet[t2])) % mod
		total = (total*31 + 61) % mod
	}

	// Phase 4: hand-decode. Regenerate the Phase 2 indices from the
	// bytes identically, decode each triple back to bytes, fold them.
	for i := 0; i < length; i += 3 {
		b0 := bytes[i]
		b1 := bytes[i+1]
		b2 := bytes[i+2]
		n := (b0 << 16) | (b1 << 8) | b2
		idx0 := (n >> 18) & 63
		idx1 := (n >> 12) & 63
		idx2 := (n >> 6) & 63
		idx3 := n & 63
		d0 := (idx0 << 2) | (idx1 >> 4)
		d1 := ((idx1 & 15) << 4) | (idx2 >> 2)
		d2 := ((idx2 & 3) << 6) | idx3
		total = (total*31 + d0) % mod
		total = (total*31 + d1) % mod
		total = (total*31 + d2) % mod
	}

	fmt.Println(length)
	fmt.Println(total)
}
