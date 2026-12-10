// state-hibernate-resume (go entry) -- 40,000 state records hibernate to an
// NDJSON tmpfile and resume, 3 cycles.
//
// Build:  go build -o state-hibernate-resume.exe main.go
// Run:    state-hibernate-resume.exe
//
// Same workload, same constants and same output as every other entry. Records
// are Rec values {id, state, hist[24], pending[6]}. Each cycle marshals every
// record to one compact JSON line, writes the whole file to the fixed
// working-directory file state-hibernate.tmp, drops the in-memory slice,
// reads the file back, json.Unmarshals each line, and advances
// state = (state*31 + sum(hist) + len(pending)) % 1000000007.
// The file is removed after each cycle. Prints one integer: the sum of all
// states modulo 1000000007 after 3 cycles.
package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"os"
	"strings"
)

const (
	recordCount = 40000
	histN  = 24
	pendN  = 6
	cycles = 3
	mod    = 1000000007
	file   = "state-hibernate.tmp"
)

type Rec struct {
	ID      int64   `json:"id"`
	State   int64   `json:"state"`
	Hist    []int64 `json:"hist"`
	Pending []int64 `json:"pending"`
}

func generate() []Rec {
	records := make([]Rec, 0, recordCount)
	for i := int64(0); i < recordCount; i++ {
		hist := make([]int64, histN)
		for j := int64(0); j < histN; j++ {
			hist[j] = ((i + 1) * (j + 3) + 17*j + 5) % 100
		}
		pending := make([]int64, pendN)
		for k := int64(0); k < pendN; k++ {
			pending[k] = ((i + 1) * (k + 7) + 29*k + 3) % 50
		}
		records = append(records, Rec{
			ID:      i,
			State:   (i*31 + 7) % mod,
			Hist:    hist,
			Pending: pending,
		})
	}
	return records
}

func main() {
	records := generate()
	for cycle := 0; cycle < cycles; cycle++ {
		var buf bytes.Buffer
		for _, rec := range records {
			line, err := json.Marshal(rec)
			if err != nil {
				fmt.Fprintln(os.Stderr, err)
				os.Exit(1)
			}
			buf.Write(line)
			buf.WriteByte('\n')
		}
		if err := os.WriteFile(file, buf.Bytes(), 0o644); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		data, err := os.ReadFile(file)
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		next := make([]Rec, 0, recordCount)
		for _, line := range strings.Split(string(data), "\n") {
			if len(line) == 0 {
				continue
			}
			var rec Rec
			if err := json.Unmarshal([]byte(line), &rec); err != nil {
				fmt.Fprintln(os.Stderr, err)
				os.Exit(1)
			}
			var sumHist int64
			for _, v := range rec.Hist {
				sumHist += v
			}
			rec.State = (rec.State*31 + sumHist + int64(len(rec.Pending))) % mod
			next = append(next, rec)
		}
		if err := os.Remove(file); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		records = next
	}

	var total int64
	for _, rec := range records {
		total = (total + rec.State) % mod
	}
	fmt.Println(total)
}
