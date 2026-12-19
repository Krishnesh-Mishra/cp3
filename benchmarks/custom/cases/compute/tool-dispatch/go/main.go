// tool-dispatch (go entry) -- 1,000 named tools in a string-keyed map,
// 600,000 LCG-driven calls, hand-built serialization and byte fold.
//
// Build:  go build -o tool-dispatch.exe main.go
// Run:    tool-dispatch.exe
//
// Same workload and output in every language entry (README has the
// table/formulas/LCG/expected values). Map: map[string]func(int64) int64;
// factory makeTool(i) returns a closure capturing kind/p/q.

package main

import (
	"fmt"
	"strconv"
)

const mod int64 = 1000003

func makeTool(i int64) func(int64) int64 {
	kind := i % 8
	p := i % 97
	q := i % 53
	return func(x int64) int64 {
		var r int64
		switch kind {
		case 0:
			r = x + p
		case 1:
			r = x*p + q
		case 2:
			r = x + q*31
		case 3:
			r = x*x + p
		case 4:
			r = x*3 + q
		case 5:
			r = x - p + mod
		case 6:
			r = x + q*q
		default:
			r = (x + p) * (q + 1)
		}
		return r % mod
	}
}

func main() {
	tools := make(map[string]func(int64) int64, 1000)
	for i := int64(0); i < 1000; i++ {
		tools["tool_"+strconv.FormatInt(i, 10)] = makeTool(i)
	}

	var state uint32 = 123456789
	next := func() uint32 {
		state = state*1664525 + 1013904223
		return state
	}

	var success int64 = 0
	var fail int64 = 0
	var h int64 = 0
	for call := int64(0); call < 600000; call++ {
		idx := int64(next() % 1000)
		arg := int64(next() % 100000)
		valid := int64(next() % 100)
		var name string
		if valid < 5 {
			bad := int64(1000 + next()%500)
			name = "tool_" + strconv.FormatInt(bad, 10)
			_, _ = tools[name]
			fail++
			continue
		}
		name = "tool_" + strconv.FormatInt(idx, 10)
		tool := tools[name]
		r := tool(arg)
		s := "{\"t\":\"" + name + "\",\"r\":" + strconv.FormatInt(r, 10) + "}"
		for i := 0; i < len(s); i++ {
			h = (h*31 + int64(s[i])) % mod
		}
		success++
	}

	fmt.Println(success)
	fmt.Println(fail)
	fmt.Println(h)
}
