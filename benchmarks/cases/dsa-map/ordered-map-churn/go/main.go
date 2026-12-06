package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	const limit, removed = 150_000, 100_000
	prefix := strings.Repeat("map-key-", 10)
	keyFor := func(index int) string {
		digits := strconv.Itoa(index)
		return prefix + "000000"[len(digits):] + digits
	}
	items := make(map[string]int64)
	var order []string
	for i := 0; i < limit; i++ {
		key := keyFor(i)
		items[key] = int64(i)
		order = append(order, key)
	}
	for i := 0; i < removed; i++ {
		delete(items, keyFor(i))
		order[i] = ""
	}
	for i := 0; i < removed; i++ {
		key := keyFor(i)
		items[key] = int64(i)
		order = append(order, key)
	}
	values := make([]int64, 0, len(items))
	for _, key := range order {
		if key != "" {
			values = append(values, items[key])
		}
	}
	var checksum int64
	for _, value := range values {
		checksum = (checksum*31 + value) % 1_000_000_007
	}
	fmt.Println(len(values))
	fmt.Println(checksum)
}
