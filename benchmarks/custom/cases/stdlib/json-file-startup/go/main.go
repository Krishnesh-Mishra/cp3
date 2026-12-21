package main

import (
	"encoding/json"
	"fmt"
	"log"
	"os"
)

func main() {
	data, err := os.ReadFile("sample.json")
	if err != nil {
		log.Fatal(err)
	}
	text := string(data)
	var value any
	if err := json.Unmarshal([]byte(text), &value); err != nil {
		log.Fatal(err)
	}
	output, err := json.Marshal(value)
	if err != nil {
		log.Fatal(err)
	}
	fmt.Println(string(output))
}
