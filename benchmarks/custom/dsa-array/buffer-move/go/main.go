package main

import "fmt"

func main() {
	const n = 4 * 1024 * 1024
	a, b := make([]byte, n), make([]byte, n)
	for i := 0; i < n; i += 127 {
		a[i] = byte(1 + i/127%251)
	}
	for i := 0; i < n; i += 131 {
		b[i] = byte(1 + i/131%249)
	}
	for k := 0; k < 512; k++ {
		width, pos, step := (256+29*k%1024)*1024, 37*k%4096, 1+k*911%65536
		switch k % 4 {
		case 0:
			copy(a[pos+step:pos+step+width], a[pos:pos+width])
		case 1:
			copy(b[pos:pos+width], b[pos+step:pos+step+width])
		case 2:
			copy(a[n/2+pos:n/2+pos+width], a[pos:pos+width])
		case 3:
			copy(b[pos:pos+width], a[n/2+pos:n/2+pos+width])
		}
		a[k*65537%n] = byte(1 + k%251)
		b[k*32771%n] = byte(1 + 3*k%249)
	}
	for _, buf := range [][]byte{a, b} {
		var sum int64
		for i, x := range buf {
			sum += int64((1 + i%251) * int(x))
		}
		fmt.Println(sum)
	}
}
