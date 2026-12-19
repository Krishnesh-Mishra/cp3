package main

import "fmt"

func main() {
	const limit, period = 4_000_000, 257
	values := make([]int64, 0, (limit+period-1)/period)
	for i := int64(0); i < limit; i++ {
		if i%period == 0 {
			values = append(values, i)
		}
	}
	var checksum int64
	for _, value := range values {
		checksum += value
	}
	fmt.Println(len(values))
	fmt.Println(checksum)
}
