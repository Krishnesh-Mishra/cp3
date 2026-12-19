package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	const limit, removed = 10_000, 6_000
	prefix := strings.Repeat("set-key-", 10)
	keyFor := func(index int) string {
		digits := strconv.Itoa(index)
		return prefix + "000000"[len(digits):] + digits
	}
	items := make(map[string]struct{})
	var order []string
	for i := 0; i < limit; i++ {
		key := keyFor(i)
		items[key] = struct{}{}
		order = append(order, key)
	}
	for i := 0; i < removed; i++ {
		delete(items, keyFor(i))
		order[i] = ""
	}
	for i := 0; i < removed; i++ {
		key := keyFor(i)
		items[key] = struct{}{}
		order = append(order, key)
	}
	values := make([]string, 0, len(items))
	for _, key := range order {
		if _, present := items[key]; present {
			values = append(values, key)
		}
	}
	var checksum int64
	for _, key := range values {
		value, err := strconv.ParseInt(key[80:], 10, 64)
		if err != nil {
			panic(err)
		}
		checksum = (checksum*31 + value) % 1_000_000_007
	}
	fmt.Println(len(values))
	fmt.Println(checksum)
}
