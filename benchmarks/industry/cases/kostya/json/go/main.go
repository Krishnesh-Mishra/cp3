package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"os"
)

type coordinate struct {
	X float64 `json:"x"`
	Y float64 `json:"y"`
	Z float64 `json:"z"`
}

func check(e error) {
	if e != nil {
		panic(e)
	}
}
func mean(source []byte) [3]float64 {
	dec := json.NewDecoder(bytes.NewReader(source))
	_, e := dec.Token()
	check(e)
	var totals [3]float64
	n := 0.0
	for dec.More() {
		key, e := dec.Token()
		check(e)
		if key == "coordinates" {
			_, e = dec.Token()
			check(e)
			for dec.More() {
				var c coordinate
				check(dec.Decode(&c))
				totals[0] += c.X
				totals[1] += c.Y
				totals[2] += c.Z
				n++
			}
			_, e = dec.Token()
			check(e)
		} else {
			var value json.RawMessage
			check(dec.Decode(&value))
		}
	}
	_, e = dec.Token()
	check(e)
	if n == 0 {
		panic("empty coordinates")
	}
	for i := range totals {
		totals[i] /= n
	}
	return totals
}
func main() {
	if mean([]byte(`{"coordinates":[{"y":0.5,"x":2.0,"z":0.25}]}`)) != [3]float64{2, .5, .25} {
		panic("self-test")
	}
	source, e := os.ReadFile(os.Args[1])
	check(e)
	phase := os.Getenv("CP3_KOSTYA_PHASE") != ""
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:start")
	}
	result := mean(source)
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:stop")
	}
	fmt.Printf("%.17g %.17g %.17g\n", result[0], result[1], result[2])
}
