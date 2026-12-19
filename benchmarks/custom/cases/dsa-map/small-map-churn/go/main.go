package main

import "fmt"

func main() {
	var total int64
	for i := int64(0); i < 160000; i++ {
		m := make(map[int64]int64)
		for key := int64(0); key < i%5; key++ {
			m[key] = i*17 + key
		}
		size := int64(len(m))
		total += size + m[size-1]
	}
	fmt.Println(total)
}
