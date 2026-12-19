package main

import (
	"fmt"
	"math/big"
	"os"
	"strconv"
)

func main() {
	n, _ := strconv.Atoi(os.Args[1])
	q, r, t := big.NewInt(1), big.NewInt(0), big.NewInt(1)
	work, quotient := new(big.Int), new(big.Int)
	three, four, ten := big.NewInt(3), big.NewInt(4), big.NewInt(10)
	k := int64(1)
	printed := 0
	line := ""
	for printed < n {
		work.Mul(q, three)
		work.Add(work, r)
		digit := quotient.Div(work, t).Int64()
		work.Mul(q, four)
		work.Add(work, r)
		other := quotient.Div(work, t).Int64()
		if digit == other {
			work.Mul(t, big.NewInt(digit))
			r.Sub(r, work)
			r.Mul(r, ten)
			q.Mul(q, ten)
			line += strconv.FormatInt(digit, 10)
			printed++
			if printed%10 == 0 || printed == n {
				fmt.Printf("%-10s\t:%d\n", line, printed)
				line = ""
			}
		} else {
			odd := big.NewInt(2*k + 1)
			work.Lsh(q, 1)
			r.Add(r, work)
			r.Mul(r, odd)
			t.Mul(t, odd)
			q.Mul(q, big.NewInt(k))
			k++
		}
	}
}
