package main

import (
	"bufio"
	"os"
	"strings"
)

func main() {
	symbols, complements := "ACGTUMRWSYKVHDBNacgtumrwsykvhdbn", "TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN"
	var table [256]byte
	for i := range symbols {
		table[symbols[i]] = complements[i]
	}
	scanner := bufio.NewScanner(os.Stdin)
	out := bufio.NewWriterSize(os.Stdout, 65536)
	defer out.Flush()
	record := make([]byte, 0)
	active := false
	emit := func() {
		column := 0
		for i := len(record) - 1; i >= 0; i-- {
			out.WriteByte(record[i])
			column++
			if column == 60 {
				out.WriteByte('\n')
				column = 0
			}
		}
		if column != 0 {
			out.WriteByte('\n')
		}
		record = record[:0]
	}
	for scanner.Scan() {
		line := scanner.Text()
		if strings.HasPrefix(line, ">") {
			if active {
				emit()
			}
			active = true
			out.WriteString(line + "\n")
		} else {
			if !active {
				panic("FASTA header required")
			}
			for i := range line {
				mapped := table[line[i]]
				if mapped == 0 {
					panic("invalid FASTA symbol")
				}
				record = append(record, mapped)
			}
		}
	}
	if active {
		emit()
	}
}
