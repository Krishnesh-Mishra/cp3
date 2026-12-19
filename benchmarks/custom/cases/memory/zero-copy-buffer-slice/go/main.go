// zero-copy-buffer-slice (go entry) -- 5,000,000 slice expressions of length
// 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Build:  go build -o zero-copy-buffer-slice.exe main.go
// Run:    zero-copy-buffer-slice.exe
//
// The view mechanism is the Go slice header: buf[a:a+128] shares the backing
// array (zero-copy pointer+length+capacity). The contrast case
// (dsa-array/buffer-copy) appends into a fresh owning buffer per iteration;
// this case creates only slice headers and reads three bytes.
package main

import "fmt"

const (
	big      = 8388608 // 8 MiB
	views    = 5000000
	viewLen  = 128
	mod      = 1000000007
	lcgRange = big - viewLen + 1
)

func main() {
	buf := make([]byte, big)
	for i := range buf {
		buf[i] = byte(32 + ((i * 31) % 95))
	}

	var state uint32 = 123456789
	var total int64 = 0
	for v := 0; v < views; v++ {
		state = state*1664525 + 1013904223
		offset := state % lcgRange
		view := buf[offset : offset+viewLen]
		n := len(view)
		total = (total + int64(view[0]) + int64(view[n/2]) + int64(view[n-1])) % mod
	}

	fmt.Println(views)
	fmt.Println(total)
}
