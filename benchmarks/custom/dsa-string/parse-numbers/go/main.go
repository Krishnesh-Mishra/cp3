package main

import "fmt"

const COUNT = 200000
const MOD = 65521

func xs_next(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func norm(v int32) int32 {
	return ((v % MOD) + MOD) % MOD
}

// Hand-written parse of the integer part only: optional '-' (45), then
// digits (48..57) until '.' (46). No library conversion is used.
func parseIntHand(codes []int32) int32 {
	idx := int32(0)
	sign := int32(1)
	if codes[idx] == 45 {
		sign = -1
		idx++
	}
	v := int32(0)
	for idx < int32(len(codes)) && codes[idx] != 46 {
		v = v*10 + (codes[idx] - 48)
		idx++
	}
	return sign * v
}

// Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
// where the exactly three fractional digits form frac (e.g. 007 -> 7).
func parseThousandthsHand(codes []int32) int32 {
	idx := int32(0)
	sign := int32(1)
	if codes[idx] == 45 {
		sign = -1
		idx++
	}
	intPart := int32(0)
	for idx < int32(len(codes)) && codes[idx] != 46 {
		intPart = intPart*10 + (codes[idx] - 48)
		idx++
	}
	idx++ // skip '.'
	frac := int32(0)
	for idx < int32(len(codes)) {
		frac = frac*10 + (codes[idx] - 48)
		idx++
	}
	return sign * (intPart*1000 + frac)
}

// Hand-written format of a thousandths value back to codes by divmod:
// optional '-', integer digits via a reversed buffer, '.', then three
// zero-padded fractional digits. Writes into buf, returns its length.
func formatBack(v int32, buf []int32) int32 {
	length := int32(0)
	neg := v < 0
	mag := v
	if neg {
		mag = -v
	}
	if neg {
		buf[length] = 45
		length++
	}
	intPart := mag / 1000
	fracPart := mag % 1000
	if intPart == 0 {
		buf[length] = 48
		length++
	} else {
		var rev [8]int32
		revLen := int32(0)
		t := intPart
		for t > 0 {
			rev[revLen] = 48 + (t % 10)
			revLen++
			t /= 10
		}
		for k := revLen - 1; k >= 0; k-- {
			buf[length] = rev[k]
			length++
		}
	}
	buf[length] = 46
	length++
	buf[length] = 48 + fracPart/100
	length++
	buf[length] = 48 + (fracPart/10)%10
	length++
	buf[length] = 48 + fracPart%10
	length++
	return length
}

func main() {
	entries := make([][]int32, 0, COUNT)
	var r uint64 = 1357
	for i := 0; i < COUNT; i++ {
		r = xs_next(r)
		neg := (r % 4) == 0
		r = xs_next(r)
		intPart := int32(r % 100000)
		r = xs_next(r)
		fracPart := int32(r % 1000)
		codes := make([]int32, 0, 10)
		if neg {
			codes = append(codes, 45)
		}
		if intPart == 0 {
			codes = append(codes, 48)
		} else {
			var rev [8]int32
			revLen := int32(0)
			t := intPart
			for t > 0 {
				rev[revLen] = 48 + (t % 10)
				revLen++
				t /= 10
			}
			for k := revLen - 1; k >= 0; k-- {
				codes = append(codes, rev[k])
			}
		}
		codes = append(codes, 46)
		codes = append(codes, 48+fracPart/100)
		codes = append(codes, 48+(fracPart/10)%10)
		codes = append(codes, 48+fracPart%10)
		entries = append(entries, codes)
	}

	var total int32
	fmtBuf := make([]int32, 16)
	for i := 0; i < COUNT; i++ {
		codes := entries[i]
		vi := parseIntHand(codes)
		total = (total*31 + norm(vi)) % MOD
		vt := parseThousandthsHand(codes)
		total = (total*31 + norm(vt)) % MOD
		flen := formatBack(vt, fmtBuf)
		for k := int32(0); k < flen; k++ {
			total = (total*31 + fmtBuf[k]) % MOD
		}
	}
	fmt.Println(COUNT)
	fmt.Println(total)
}
