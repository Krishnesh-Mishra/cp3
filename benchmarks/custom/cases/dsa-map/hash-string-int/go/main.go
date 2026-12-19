// hash-string-int (go entry) -- one hand-written open-addressing table
// (parallel arrays, linear probing) exercised with integer keys, then reset
// and exercised with string keys. No builtin map is used.
//
// Build:  go build -o hash-string-int.exe main.go
// Run:    hash-string-int.exe
//
// Expected output: 181169 then 34992.

package main

import "fmt"

const CAP = 524288
const INT_OPS = 200000
const STR_OPS = 100000
const MOD = 65521

var usedArr [CAP]uint8
var keyIntArr [CAP]int64
var keyHashArr [CAP]uint64
var valArr [CAP]int64
var strArr [CAP]string

func xsNext(x uint64) uint64 {
	y := x
	y ^= y << 13
	y ^= y >> 7
	y ^= y << 17
	return y
}

func hashInt(key uint64) uint64 {
	z := key + 0x9E3779B97F4A7C15
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
	z = (z ^ (z >> 27)) * 0x94D049BB133111EB
	return z ^ (z >> 31)
}

func hashString(s string) uint64 {
	h := uint64(14695981039346656037)
	for i := 0; i < len(s); i++ {
		c := uint64(s[i] - 'a')
		h = (h ^ c) * 1099511628211
	}
	return h
}

func putInt(key int64, value int64) int64 {
	h := hashInt(uint64(key))
	idx := int(h & 524287)
	for usedArr[idx] != 0 {
		if keyHashArr[idx] == h && keyIntArr[idx] == key {
			valArr[idx] = value
			return 0
		}
		idx = (idx + 1) & (CAP - 1)
	}
	usedArr[idx] = 1
	keyIntArr[idx] = key
	keyHashArr[idx] = h
	valArr[idx] = value
	return 1
}

func getInt(key int64) int64 {
	h := hashInt(uint64(key))
	idx := int(h & 524287)
	for usedArr[idx] != 0 {
		if keyHashArr[idx] == h && keyIntArr[idx] == key {
			return valArr[idx]
		}
		idx = (idx + 1) & (CAP - 1)
	}
	return -1
}

func putString(s string, value int64) int64 {
	h := hashString(s)
	idx := int(h & 524287)
	for usedArr[idx] != 0 {
		if keyHashArr[idx] == h && strArr[idx] == s {
			valArr[idx] = value
			return 0
		}
		idx = (idx + 1) & (CAP - 1)
	}
	usedArr[idx] = 1
	keyHashArr[idx] = h
	strArr[idx] = s
	valArr[idx] = value
	return 1
}

func getString(s string) int64 {
	h := hashString(s)
	idx := int(h & 524287)
	for usedArr[idx] != 0 {
		if keyHashArr[idx] == h && strArr[idx] == s {
			return valArr[idx]
		}
		idx = (idx + 1) & (CAP - 1)
	}
	return -1
}

func main() {
	r := uint64(12345)
	var distinctInt int64
	var total int64
	for i := int64(0); i < INT_OPS; i++ {
		r = xsNext(r)
		key := int64(r % 1000000)
		distinctInt += putInt(key, key*3+1)
	}
	r = 12345
	for i := int64(0); i < INT_OPS; i++ {
		r = xsNext(r)
		key := int64(r % 1000000)
		found := getInt(key)
		fv := found
		if fv < 0 {
			fv = 0
		}
		total = (total*31 + (fv % MOD)) % MOD
	}
	total = (total*31 + distinctInt) % MOD

	for i := range usedArr {
		usedArr[i] = 0
	}
	var distinctString int64
	r = 12345
	for i := int64(0); i < STR_OPS; i++ {
		buf := make([]byte, 8)
		var first int64
		var last int64
		for j := int64(0); j < 8; j++ {
			r = xsNext(r)
			c := int64(r % 26)
			if j == 0 {
				first = c
			}
			if j == 7 {
				last = c
			}
			buf[j] = byte('a' + c)
		}
		distinctString += putString(string(buf), first*100+last)
	}
	r = 12345
	for i := int64(0); i < STR_OPS; i++ {
		buf := make([]byte, 8)
		for j := int64(0); j < 8; j++ {
			r = xsNext(r)
			c := int64(r % 26)
			buf[j] = byte('a' + c)
		}
		found := getString(string(buf))
		fv := found
		if fv < 0 {
			fv = 0
		}
		total = (total*31 + (fv % MOD)) % MOD
	}
	total = (total*31 + distinctString) % MOD

	fmt.Println(distinctInt)
	fmt.Println(total)
}
