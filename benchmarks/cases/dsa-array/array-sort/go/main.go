package main

import (
	"fmt"
	"os"
	"slices"
	"strings"
)

func makeValues() []int32 {
	words := strings.Fields("India is a Great Country")
	a, b := 0, 1
	var text strings.Builder
	for i := 0; i < 12000; i++ {
		for j := len(words) - 1; j > 0; j-- {
			a, b = b, (a+b)%60
			k := a % (j + 1)
			words[j], words[k] = words[k], words[j]
		}
		if i != 0 {
			text.WriteByte(' ')
		}
		text.WriteString(strings.Join(words, " "))
	}
	values := make([]int32, 0, 240000)
	for _, character := range strings.ToLower(text.String()) {
		if character != ' ' {
			values = append(values, character-'a'+1)
		}
	}
	return values
}

func parallelSort(values []int32) []int32 {
	middle := len(values) / 2
	left, right := values[:middle], values[middle:]
	done := make(chan struct{})
	go func() {
		slices.Sort(left)
		close(done)
	}()
	slices.Sort(right)
	<-done
	merged := make([]int32, 0, len(values))
	for len(left) != 0 && len(right) != 0 {
		if left[0] <= right[0] {
			merged, left = append(merged, left[0]), left[1:]
		} else {
			merged, right = append(merged, right[0]), right[1:]
		}
	}
	return append(append(merged, left...), right...)
}

func main() {
	values := makeValues()
	if len(os.Args) > 1 && os.Args[1] == "parallel" {
		values = parallelSort(values)
	} else {
		slices.Sort(values)
	}
	var checksum int32
	for _, value := range values {
		checksum = (checksum*31 + value) % 65521
	}
	fmt.Println(len(values))
	fmt.Println(checksum)
}
