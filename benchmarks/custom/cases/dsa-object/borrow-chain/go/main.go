package main

import "fmt"

type cell struct{ value int64 }

func read(c *cell) int64   { return c.value }
func middle(c *cell) int64 { return read(c) }
func outer(c *cell) int64  { return middle(c) }

func main() {
	var total int64
	for i := int64(0); i < 5000000; i++ {
		c := cell{value: i}
		total += outer(&c)
	}
	fmt.Println(total)
}
