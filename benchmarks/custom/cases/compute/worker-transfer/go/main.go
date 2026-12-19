// worker-transfer (go entry) -- 4 persistent goroutines with channels
// as the worker mechanism (Go has no separate worker-thread surface).
//
// Build: go build -o worker-transfer.exe main.go
// Run:   worker-transfer.exe
package main

import (
	"fmt"
	"strings"
	"sync"
)

const (
	workersN = 4
	rounds   = 800
	mod      = 1000003
)

type Inner struct {
	Values []int64
}

type Msg struct {
	ID    int64
	Kind  int64
	Text  string
	Inner Inner
}

func makeMsg(t int64) Msg {
	kind := t % 3
	if kind == 1 {
		values := make([]int64, 1024)
		for i := range values {
			values[i] = (int64(i)*37 + t*101) % 10007
		}
		return Msg{ID: t, Kind: kind, Inner: Inner{Values: values}}
	}
	n := 32768
	if kind == 0 {
		n = 65536
	}
	var b strings.Builder
	b.Grow(n)
	for i := 0; i < n; i++ {
		var code int64
		if kind == 0 {
			code = 97 + ((int64(i)*7 + t*13) % 26)
		} else {
			code = 33 + ((int64(i)*31 + t*17) % 94)
		}
		b.WriteByte(byte(code))
	}
	return Msg{ID: t, Kind: kind, Text: b.String(), Inner: Inner{Values: []int64{}}}
}

func fold(reply Msg, total int64) int64 {
	total = (total*31 + reply.Kind) % mod
	var length, first, last, s int64
	if reply.Kind == 1 {
		seq := reply.Inner.Values
		length = int64(len(seq))
		first = seq[0]
		last = seq[len(seq)-1]
		for _, v := range seq {
			s += v
		}
	} else {
		length = int64(len(reply.Text))
		first = int64(reply.Text[0])
		last = int64(reply.Text[len(reply.Text)-1])
		for i := 0; i < len(reply.Text); i++ {
			s += int64(reply.Text[i])
		}
	}
	total = (total*31 + length) % mod
	total = (total*31 + first) % mod
	total = (total*31 + last) % mod
	total = (total*31 + (s % mod)) % mod
	return total
}

func main() {
	ins := make([]chan Msg, workersN)
	outs := make([]chan Msg, workersN)
	var wg sync.WaitGroup
	for w := 0; w < workersN; w++ {
		ins[w] = make(chan Msg, 1)
		outs[w] = make(chan Msg, 1)
		wg.Add(1)
		go func(in <-chan Msg, out chan<- Msg) {
			defer wg.Done()
			for msg := range in {
				if msg.Kind < 0 {
					break
				}
				out <- msg
			}
		}(ins[w], outs[w])
	}

	var total int64
	for round := 0; round < rounds; round++ {
		for w := 0; w < workersN; w++ {
			ins[w] <- makeMsg(int64(round*workersN + w))
		}
		for w := 0; w < workersN; w++ {
			total = fold(<-outs[w], total)
		}
	}

	for w := 0; w < workersN; w++ {
		ins[w] <- Msg{ID: -1, Kind: -1}
		close(ins[w])
	}
	wg.Wait()
	fmt.Println(rounds * workersN)
	fmt.Println(total)
}
