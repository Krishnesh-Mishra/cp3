package main

import (
	"fmt"
	"io"
	"os"
	"regexp"
)

func main() {
	input, _ := io.ReadAll(os.Stdin)
	initial := len(input)
	dna := regexp.MustCompile(">[^\n]*\n|\n").ReplaceAll(input, nil)
	clean := len(dna)
	for _, p := range []string{"agggtaaa|tttaccct", "[cgt]gggtaaa|tttaccc[acg]", "a[act]ggtaaa|tttacc[agt]t", "ag[act]gtaaa|tttac[agt]ct", "agg[act]taaa|ttta[agt]cct", "aggg[acg]aaa|ttt[cgt]ccct", "agggt[cgt]aa|tt[acg]accct", "agggta[cgt]a|t[acg]taccct", "agggtaa[cgt]|[acg]ttaccct"} {
		fmt.Printf("%s %d\n", p, len(regexp.MustCompile(p).FindAllIndex(dna, -1)))
	}
	for _, pair := range [][2]string{{"tHa[Nt]", "<4>"}, {"aND|caN|Ha[DS]|WaS", "<3>"}, {"a[NSt]|BY", "<2>"}, {"<[^>]*>", "|"}, {"\\|[^|][^|]*\\|", "-"}} {
		dna = regexp.MustCompile(pair[0]).ReplaceAll(dna, []byte(pair[1]))
	}
	fmt.Printf("\n%d\n%d\n%d\n", initial, clean, len(dna))
}
