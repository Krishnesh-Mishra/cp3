package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"math"
	"os"
)

type feature struct {
	Geometry struct {
		Coordinates [][][]float64 `json:"coordinates"`
	} `json:"geometry"`
}

func check(e error) {
	if e != nil {
		panic(e)
	}
}
func main() {
	source, e := os.ReadFile(os.Args[1])
	check(e)
	dec := json.NewDecoder(bytes.NewReader(source))
	_, e = dec.Token()
	check(e)
	var positions, longitude, latitude int64
	for dec.More() {
		key, e := dec.Token()
		check(e)
		if key == "features" {
			_, e = dec.Token()
			check(e)
			for dec.More() {
				var value feature
				check(dec.Decode(&value))
				for _, ring := range value.Geometry.Coordinates {
					for _, position := range ring {
						if len(position) != 2 {
							panic("invalid position")
						}
						longitude += int64(math.Trunc(position[0] * 10000))
						latitude += int64(math.Trunc(position[1] * 10000))
						positions++
					}
				}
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
	fmt.Printf("%d\n%d\n%d\n", positions, longitude, latitude)
}
