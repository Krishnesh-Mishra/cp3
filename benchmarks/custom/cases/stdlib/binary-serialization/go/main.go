// binary-serialization (go entry) -- generate 80,000 records, encode them
// two-pass into one exact-size []byte with encoding/binary (little-endian),
// decode sequentially verifying every field (floats by raw bits), and fold.
//
// Build: go build -o binary-serialization.exe main.go
// Run:   binary-serialization.exe
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.
package main

import (
	"encoding/binary"
	"fmt"
	"math"
)

const records = 80000
const mod = int64(1000000007)
const modSmall = int64(1000003)

type record struct {
	id     int32
	score  float64
	name   []byte
	tags   [][]byte
	hasOpt bool
	opt    float64
}

func main() {
	recs := make([]record, 0, records)
	for i := 0; i < records; i++ {
		tags := make([][]byte, 0, i%5)
		for t := 0; t < i%5; t++ {
			tags = append(tags, []byte(fmt.Sprintf("t%d", t)))
		}
		hasOpt := i%3 == 0
		opt := 0.0
		if hasOpt {
			opt = float64((i*53)%10000) / 1000.0
		}
		recs = append(recs, record{
			id:     int32(i),
			score:  float64((i*37)%100000) / 1000.0,
			name:   []byte(fmt.Sprintf("rec-%d", i)),
			tags:   tags,
			hasOpt: hasOpt,
			opt:    opt,
		})
	}

	size := 4
	for _, r := range recs {
		size += 1 + 4 + 8 + 2 + len(r.name)
		for _, tag := range r.tags {
			size += 2 + len(tag)
		}
		if r.hasOpt {
			size += 8
		}
	}

	buf := make([]byte, size)
	pos := 0
	binary.LittleEndian.PutUint32(buf[pos:], records)
	pos += 4
	for _, r := range recs {
		flags := byte(len(r.tags) << 1)
		if r.hasOpt {
			flags |= 1
		}
		buf[pos] = flags
		pos++
		binary.LittleEndian.PutUint32(buf[pos:], uint32(r.id))
		pos += 4
		binary.LittleEndian.PutUint64(buf[pos:], math.Float64bits(r.score))
		pos += 8
		binary.LittleEndian.PutUint16(buf[pos:], uint16(len(r.name)))
		pos += 2
		pos += copy(buf[pos:], r.name)
		for _, tag := range r.tags {
			binary.LittleEndian.PutUint16(buf[pos:], uint16(len(tag)))
			pos += 2
			pos += copy(buf[pos:], tag)
		}
		if r.hasOpt {
			binary.LittleEndian.PutUint64(buf[pos:], math.Float64bits(r.opt))
			pos += 8
		}
	}
	if pos != size {
		panic("encode length")
	}

	encodedLength := int64(len(buf))
	var idSum int64
	var bitsFold int64
	var nameHash int64

	pos = 0
	if binary.LittleEndian.Uint32(buf[pos:]) != records {
		panic("count")
	}
	pos += 4
	for _, r := range recs {
		wantFlags := byte(len(r.tags) << 1)
		if r.hasOpt {
			wantFlags |= 1
		}
		if buf[pos] != wantFlags {
			panic("flags")
		}
		pos++
		id := int32(binary.LittleEndian.Uint32(buf[pos:]))
		pos += 4
		if id != r.id {
			panic("id")
		}
		idSum = (idSum + int64(id)) % mod
		bits := binary.LittleEndian.Uint64(buf[pos:])
		pos += 8
		if bits != math.Float64bits(r.score) {
			panic("score bits")
		}
		bitsFold = foldBits(bitsFold, bits)
		nameLen := int(binary.LittleEndian.Uint16(buf[pos:]))
		pos += 2
		if nameLen != len(r.name) {
			panic("name len")
		}
		for k := 0; k < nameLen; k++ {
			b := buf[pos]
			if b != r.name[k] {
				panic("name byte")
			}
			nameHash = (nameHash*31 + int64(b)) % modSmall
			pos++
		}
		for _, tag := range r.tags {
			tagLen := int(binary.LittleEndian.Uint16(buf[pos:]))
			pos += 2
			if tagLen != len(tag) {
				panic("tag len")
			}
			for k := 0; k < tagLen; k++ {
				b := buf[pos]
				if b != tag[k] {
					panic("tag byte")
				}
				nameHash = (nameHash*31 + int64(b)) % modSmall
				pos++
			}
		}
		if r.hasOpt {
			bits = binary.LittleEndian.Uint64(buf[pos:])
			pos += 8
			if bits != math.Float64bits(r.opt) {
				panic("opt bits")
			}
			bitsFold = foldBits(bitsFold, bits)
		}
	}
	if pos != len(buf) {
		panic("decode length")
	}

	fmt.Println(encodedLength)
	fmt.Println(idSum)
	fmt.Println(bitsFold)
	fmt.Println(nameHash)
}

func foldBits(h int64, bits uint64) int64 {
	lo := int64(bits & 0xFFFFFFFF)
	hi := int64(bits >> 32)
	return (h*31 + lo%modSmall + hi%modSmall) % mod
}
