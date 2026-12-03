package main

import "fmt"

func makeTriple(value int64) []int64 {
	return []int64{value, value + 1, value + 2}
}

func main() {
	var total int64
	for i := int64(0); i < 3000000; i++ {
		values := makeTriple(i)
		total += values[0] + values[1] + values[2]
	}
	fmt.Println(total)
}
