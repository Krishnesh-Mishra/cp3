package main

/*
#cgo LDFLAGS: -L${SRCDIR} -lbridge
#include "bridge.h"
#include <stdlib.h>
*/
import "C"
import (
	"fmt"
	"unsafe"
)

func run(n int) {
	p := C.struct_Point{x: 7, y: 19}
	text := C.CString("abcdefghijklmnopqrstuvwxyz0123456789")
	defer C.free(unsafe.Pointer(text))
	items := [...]*C.char{C.CString("red"), C.CString("green"), C.CString("blue"), C.CString("yellow")}
	for _, item := range items {
		defer C.free(unsafe.Pointer(item))
	}
	var data [32]C.uchar
	sum := 0
	start := C.now_ms()
	for i := 0; i < n; i++ {
		sum += int(C.scalar(C.int(i)))
	}
	fmt.Println("scalar", sum, C.now_ms()-start)

	sum = 0
	start = C.now_ms()
	for i := 0; i < n; i++ {
		sum += int(C.label(C.int(i), text))
	}
	fmt.Println("label", sum, C.now_ms()-start)

	sum = 0
	start = C.now_ms()
	for i := 0; i < n; i++ {
		sum += int(C.names(C.int(i), &items[0], 4))
	}
	fmt.Println("names", sum, C.now_ms()-start)

	sum = 0
	start = C.now_ms()
	for i := 0; i < n; i++ {
		sum += int(C.point(C.int(i), &p))
	}
	fmt.Println("point", sum, C.now_ms()-start)

	sum = 0
	start = C.now_ms()
	for i := 0; i < n; i++ {
		sum += int(C.write_byte(C.int(i), &data[0], 32))
	}
	fmt.Println("write_byte", sum, C.now_ms()-start)

	sum = 0
	start = C.now_ms()
	for i := 0; i < n; i++ {
		sum += len(C.GoString(C.response(C.int(i))))
	}
	fmt.Println("response", sum, C.now_ms()-start)
}

func main() {
	run(16384)
	run(524288)
}
