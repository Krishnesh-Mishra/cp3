package main

import (
	"bufio"
	"fmt"
	"os"
	"strconv"
)

const alu = "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA"

var seed = 42

func draw() float64 { seed = (seed*3877 + 29573) % 139968; return float64(seed) / 139968 }
func sequence(out *bufio.Writer, n int, choose func(int) byte) {
	line := make([]byte, 0, 60)
	for i := 0; i < n; i++ {
		line = append(line, choose(i))
		if len(line) == 60 {
			out.Write(line)
			out.WriteByte('\n')
			line = line[:0]
		}
	}
	if len(line) > 0 {
		out.Write(line)
		out.WriteByte('\n')
	}
}
func random(out *bufio.Writer, n int, alphabet string, weights []float64) {
	for i := 1; i < len(weights); i++ {
		weights[i] += weights[i-1]
	}
	sequence(out, n, func(_ int) byte {
		value := draw()
		j := 0
		for j+1 < len(weights) && value >= weights[j] {
			j++
		}
		return alphabet[j]
	})
}
func main() {
	n, _ := strconv.Atoi(os.Args[1])
	out := bufio.NewWriterSize(os.Stdout, 65536)
	defer out.Flush()
	fmt.Fprintln(out, ">ONE Homo sapiens alu")
	sequence(out, 2*n, func(i int) byte { return alu[i%len(alu)] })
	fmt.Fprintln(out, ">TWO IUB ambiguity codes")
	random(out, 3*n, "acgtBDHKMNRSVWY", []float64{.27, .12, .12, .27, .02, .02, .02, .02, .02, .02, .02, .02, .02, .02, .02})
	fmt.Fprintln(out, ">THREE Homo sapiens frequency")
	random(out, 5*n, "acgt", []float64{.3029549426680, .1979883004921, .1975473066391, .3015094502008})
}
