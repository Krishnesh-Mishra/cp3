// template-format (go entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere.
//
// Build:  go build -o template-format.exe main.go
// Run:    template-format.exe

package main

import "fmt"

const RECORDS = 20000
const MOD = 65521

// Template codes for:
// user={name} score={score} ratio={ratio} ok={ok} items={items}
var templateCodes = []int64{
	117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
	115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
	114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
	111, 107, 61, 123, 111, 107, 125, 32,
	105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
}

var keyName = []int64{110, 97, 109, 101}
var keyScore = []int64{115, 99, 111, 114, 101}
var keyRatio = []int64{114, 97, 116, 105, 111}
var keyOk = []int64{111, 107}
var keyItems = []int64{105, 116, 101, 109, 115}

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

// Hand-written decimal formatting by divmod: digits via a reversed buffer,
// no leading zeros except 0 itself. Writes into out at outLen, returns
// the new length.
func appendDecimal(out []int64, outLen int64, value int64) int64 {
	if value == 0 {
		out[outLen] = 48
		return outLen + 1
	}
	var rev [8]int64
	revLen := int64(0)
	t := value
	for t > 0 {
		rev[revLen] = 48 + (t % 10)
		revLen++
		t /= 10
	}
	for k := revLen - 1; k >= 0; k-- {
		out[outLen] = rev[k]
		outLen++
	}
	return outLen
}

// Hand comparison of aLen codes in a against bLen codes in b.
func equalCodes(a []int64, aLen int64, b []int64, bLen int64) bool {
	if aLen != bLen {
		return false
	}
	i := int64(0)
	for i < aLen {
		if a[i] != b[i] {
			return false
		}
		i++
	}
	return true
}

func main() {
	state := uint64(13579)
	var total int64
	out := make([]int64, 128)
	for rec := 0; rec < RECORDS; rec++ {
		var nameCodes [5]int64
		for j := 0; j < 5; j++ {
			state = xsNext(state)
			nameCodes[j] = 97 + int64(state%26)
		}
		state = xsNext(state)
		score := int64(state % 100000)
		state = xsNext(state)
		ratioThousandths := int64(state % 100000)
		state = xsNext(state)
		ok := (state % 2) == 0
		var items [3]int64
		for j := 0; j < 3; j++ {
			state = xsNext(state)
			items[j] = int64(state % 1000)
		}

		outLen := int64(0)
		templateLen := int64(len(templateCodes))
		ti := int64(0)
		for ti < templateLen {
			code := templateCodes[ti]
			if code != 123 {
				out[outLen] = code
				outLen++
				ti++
			} else {
				ti++ // skip '{'
				var ph [8]int64
				phLen := int64(0)
				for ti < templateLen && templateCodes[ti] != 125 {
					ph[phLen] = templateCodes[ti]
					phLen++
					ti++
				}
				ti++ // skip '}'
				if equalCodes(ph[:], phLen, keyName, 4) {
					j := int64(0)
					for j < 5 {
						out[outLen] = nameCodes[j]
						outLen++
						j++
					}
				} else if equalCodes(ph[:], phLen, keyScore, 5) {
					outLen = appendDecimal(out, outLen, score)
				} else if equalCodes(ph[:], phLen, keyRatio, 5) {
					intPart := ratioThousandths / 1000
					frac := ratioThousandths % 1000
					outLen = appendDecimal(out, outLen, intPart)
					out[outLen] = 46
					outLen++
					out[outLen] = 48 + frac/100
					outLen++
					out[outLen] = 48 + (frac/10)%10
					outLen++
					out[outLen] = 48 + frac%10
					outLen++
				} else if equalCodes(ph[:], phLen, keyOk, 2) {
					if ok {
						out[outLen] = 116
						outLen++
						out[outLen] = 114
						outLen++
						out[outLen] = 117
						outLen++
						out[outLen] = 101
						outLen++
					} else {
						out[outLen] = 102
						outLen++
						out[outLen] = 97
						outLen++
						out[outLen] = 108
						outLen++
						out[outLen] = 115
						outLen++
						out[outLen] = 101
						outLen++
					}
				} else if equalCodes(ph[:], phLen, keyItems, 5) {
					out[outLen] = 91
					outLen++
					outLen = appendDecimal(out, outLen, items[0])
					out[outLen] = 44
					outLen++
					out[outLen] = 32
					outLen++
					outLen = appendDecimal(out, outLen, items[1])
					out[outLen] = 44
					outLen++
					out[outLen] = 32
					outLen++
					outLen = appendDecimal(out, outLen, items[2])
					out[outLen] = 93
					outLen++
				}
			}
		}

		total = (total*31 + outLen) % MOD
		i := int64(0)
		for i < outLen {
			total = (total*31 + out[i]) % MOD
			i++
		}
	}

	fmt.Println(RECORDS)
	fmt.Println(total)
}
