package main

import (
	"bufio"
	"fmt"
	"os"
	"strings"
)

func interpret(text string, quiet bool) int {
	ops := []byte{}
	target, stack := []int{}, []int{}
	for i := range text {
		c := text[i]
		if !strings.ContainsRune("+-<>.[]", rune(c)) {
			continue
		}
		at := len(ops)
		ops = append(ops, c)
		target = append(target, 0)
		if c == '[' {
			stack = append(stack, at)
		} else if c == ']' {
			start := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			target[start] = at
			target[at] = start
		}
	}
	if len(stack) != 0 {
		panic("unmatched bracket")
	}
	cells := []int{0}
	pos, s1, s2 := 0, 0, 0
	out := bufio.NewWriter(os.Stdout)
	defer out.Flush()
	for pc := 0; pc < len(ops); pc++ {
		switch ops[pc] {
		case '+':
			cells[pos]++
		case '-':
			cells[pos]--
		case '>':
			pos++
			if pos == len(cells) {
				cells = append(cells, make([]int, len(cells))...)
			}
		case '<':
			pos--
			if pos < 0 {
				panic("negative tape")
			}
		case '.':
			if quiet {
				s1 = (s1 + cells[pos]) % 255
				s2 = (s2 + s1) % 255
			} else {
				out.WriteByte(byte(cells[pos]))
			}
		case '[':
			if cells[pos] <= 0 {
				pc = target[pc]
			}
		case ']':
			if cells[pos] > 0 {
				pc = target[pc]
			}
		}
	}
	return s2*256 + s1
}
func main() {
	if interpret("++[>++[>+++<-]<-]>>.", true) != 3084 {
		panic("self-test")
	}
	text, e := os.ReadFile(os.Args[1])
	if e != nil {
		panic(e)
	}
	quiet := os.Getenv("QUIET") != ""
	phase := os.Getenv("CP3_KOSTYA_PHASE") != ""
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:start")
	}
	result := interpret(string(text), quiet)
	if phase {
		fmt.Fprintln(os.Stderr, "@@kostya:stop")
	}
	if quiet {
		fmt.Println("Output checksum:", result)
	}
}
