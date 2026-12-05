package main

import (
	"fmt"
	"strings"
)

func main() {
	text := strings.Repeat("abcde01234", 1024)
	var checksum int64
	for i := 0; i < 500_000; i++ {
		start := i % 127
		end := 2048 + i%251
		part := text[start:end]
		checksum += int64(strings.Index(part, "01234"))
		checksum += int64(strings.LastIndex(part, "abcde"))
	}
	fmt.Println(checksum)
}
