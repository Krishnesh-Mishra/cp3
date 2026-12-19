package main

import (
	"encoding/base64"
	"fmt"
	"os"
	"strconv"
	"strings"
)

func main() {
	if base64.StdEncoding.EncodeToString([]byte("hello")) != "aGVsbG8=" {
		panic("self-test")
	}
	n, _ := strconv.Atoi(os.Args[1])
	k, _ := strconv.Atoi(os.Args[2])
	source := []byte(strings.Repeat("a", n))
	encoded := base64.StdEncoding.EncodeToString(source)
	decoded, _ := base64.StdEncoding.DecodeString(encoded)
	phase := os.Getenv("CP3_KOSTYA_PHASE") != ""
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:start")
	}
	var enc, dec int64
	for i := 0; i < k; i++ {
		enc += int64(len(base64.StdEncoding.EncodeToString(source)))
	}
	for i := 0; i < k; i++ {
		v, e := base64.StdEncoding.DecodeString(encoded)
		if e != nil {
			panic(e)
		}
		dec += int64(len(v))
	}
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:stop")
	}
	fmt.Printf("encode %s %s %d\ndecode %s %s %d\n", source[:4], encoded[:4], enc, encoded[:4], decoded[:4], dec)
}
