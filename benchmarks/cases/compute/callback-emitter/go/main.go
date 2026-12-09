package main

import "fmt"

const LISTENERS = 20000
const ROUNDS = 1000
const MOD = 65521

type emitter struct {
	lists [4][]func(int64)
}

func (e *emitter) on(code int, listener func(int64)) {
	e.lists[code] = append(e.lists[code], listener)
}

func (e *emitter) emit(code int, payload int64) {
	for _, listener := range e.lists[code] {
		listener(payload)
	}
}

func makeListener(k int64, total *int64) func(int64) {
	return func(payload int64) {
		*total = (*total*31 + (payload + k)) % MOD
	}
}

func main() {
	var total int64
	var em emitter
	for k := int64(0); k < LISTENERS; k++ {
		code := int(k % 4)
		em.on(code, makeListener(k, &total))
	}
	for r := int64(0); r < ROUNDS; r++ {
		for code := 0; code < 4; code++ {
			em.emit(code, r)
		}
	}
	fmt.Println(LISTENERS)
	fmt.Println(total)
}
