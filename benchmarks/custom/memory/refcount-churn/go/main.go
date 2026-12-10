// refcount-churn (go entry) -- ZERO allocation inside the hot loop: 1024
// preallocated objects and a 4096-slot ring of object pointers;
// 8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
// (overwriting drops the previous reference) -> fold read. Go pointers are
// traced by the GC, not reference-counted: the pass/store/drop here is a
// pointer copy, which is exactly the honest contrast with the Rc/shared_ptr
// entries. One checksum at the end.
//
// Build:  go build -o refcount-churn.exe main.go
// Run:    refcount-churn.exe
//
// Same workload and same output in every language entry (expected value in
// the task README). The pool and ring are fully preallocated; the loop body
// creates no objects, arrays or collections in any entry.

package main

import "fmt"

type Obj struct {
	id  int64
	val int64
}

func f1(o *Obj) *Obj { return o }
func f2(o *Obj) *Obj { return o }
func f3(o *Obj) *Obj { return o }

func main() {
	const pool int64 = 1024
	const ring int64 = 4096
	const iter int64 = 8000000
	const mod int64 = 1000000007

	objects := make([]*Obj, pool)
	for i := int64(0); i < pool; i++ {
		objects[i] = &Obj{id: i, val: (i*1103515245 + 12345) % 1000003}
	}
	slots := make([]*Obj, ring) // all nil

	var state uint32 = 123456789
	var total int64 = 0
	for it := int64(0); it < iter; it++ {
		state ^= state << 13
		state ^= state >> 17
		state ^= state << 5
		obj := f3(f2(f1(objects[state%1024])))
		slots[it%ring] = obj
		total = (total + obj.val) % mod
		if it%1024 == 0 {
			temp := obj
			temp = nil
			_ = temp
		}
	}
	fmt.Println(total)
}
