package main

import "fmt"

func main() {
	const limit = 200_000
	items := make(map[int64]bool, limit)
	for key := int64(0); key < limit; key++ {
		items[key] = true
	}
	var checksum int64
	for key := int64(0); key < limit; key++ {
		if items[key] {
			checksum += key
		}
	}
	fmt.Println(len(items))
	fmt.Println(checksum)
}
