// megamorphic-calls (go entry) -- mono vs megamorphic call sites. The mono
// phase fills a slice of 200,000 Circles only behind the Shape interface and
// folds every Area() through a Shape-typed variable; the mega phase refills
// the same fold with a mixed slice of four shape kinds behind Shape.
//
// Build:  go build -o megamorphic-calls.exe main.go
// Run:    megamorphic-calls.exe
//
// Same workload and same output in every language entry (expected output in
// the task README).

package main

import "fmt"

type Shape interface {
	Area() int64
}

type Circle struct {
	radius int64
}

func (c Circle) Area() int64 { return c.radius * c.radius }

type Square struct {
	side int64
}

func (s Square) Area() int64 { return s.side * s.side }

type Rect struct {
	width  int64
	height int64
}

func (r Rect) Area() int64 { return r.width * r.height }

type Triangle struct {
	base   int64
	height int64
}

func (t Triangle) Area() int64 { return (t.base * t.height) / 2 }

func main() {
	const count int64 = 200000
	const mod int64 = 65521

	arrayMono := make([]Shape, 0, count)
	for i := int64(0); i < count; i++ {
		arrayMono = append(arrayMono, Circle{radius: i%97 + 1})
	}

	var total int64 = 0
	for i := int64(0); i < count; i++ {
		var shape Shape = arrayMono[i]
		total = (total*31 + (shape.Area() % mod)) % mod
	}

	arrayMega := make([]Shape, 0, count)
	for i := int64(0); i < count; i++ {
		switch i % 4 {
		case 0:
			arrayMega = append(arrayMega, Circle{radius: i%97 + 1})
		case 1:
			arrayMega = append(arrayMega, Square{side: i%89 + 1})
		case 2:
			arrayMega = append(arrayMega, Rect{width: i%83 + 1, height: i%79 + 1})
		default:
			arrayMega = append(arrayMega, Triangle{base: i%73 + 1, height: i%71 + 1})
		}
	}

	for i := int64(0); i < count; i++ {
		var shape Shape = arrayMega[i]
		total = (total*31 + (shape.Area() % mod)) % mod
	}

	fmt.Println(count)
	fmt.Println(total)
}
