package main

import "fmt"

func classify(key string) int64 {
	switch key {
	case "a":
		return 1
	case "aa":
		return 2
	case "aaa":
		return 3
	case "aaaa":
		return 4
	case "aaaaa":
		return 5
	case "aaaaaa":
		return 6
	case "aaaaaaa":
		return 7
	case "aaaaaaaa":
		return 8
	case "aaaaaaaaa":
		return 9
	case "aaaaaaaaaa":
		return 10
	case "aaaaaaaaaaa":
		return 11
	case "aaaaaaaaaaaa":
		return 12
	case "aaaaaaaaaaaaa":
		return 13
	case "aaaaaaaaaaaaaa":
		return 14
	case "aaaaaaaaaaaaaaa":
		return 15
	case "aaaaaaaaaaaaaaaa":
		return 16
	default:
		return 17
	}
}

func main() {
	keys := [...]string{"a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss"}
	var checksum int64
	for i := 0; i < 2_000_000; i++ {
		checksum += classify(keys[i%len(keys)])
	}
	fmt.Println(checksum)
}
