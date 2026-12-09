package main

import (
	"fmt"
	"strings"
)

func main() {
	text := strings.Repeat("abcde01234", 1024)
	var checksum uint64
	for i := 0; i < 1_000_000; i++ {
		start := i % 127
		end := 2048 + i%251
		checksum += uint64(len(text[start:end]))
		checksum += uint64(len(text[start:end]))
	}
	fmt.Println(checksum)
}
