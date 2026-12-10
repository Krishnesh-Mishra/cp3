// durable-checkpoint (go entry) -- kill-and-recover checkpointing.
//
// Modes (argv[1]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append line + File.Sync), print
//            "READY 10000" (flushed by the direct write), then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.

package main

import (
	"fmt"
	"os"
	"strconv"
	"strings"
)

const (
	total       = 20000
	commitFirst = 10000
	prime       = 1000003
	logName     = "checkpoint.log"
	tmpName     = "checkpoint.log.tmp"
)

func value(seq int64) int64 { return (seq*37 + 11) % 10007 }

func checksum(seq, val int64) int64 { return (seq*1009 + val*917 + 13) % prime }

func line(seq int64) string {
	val := value(seq)
	return fmt.Sprintf("%d,%d,%d\n", seq, val, checksum(seq, val))
}

func must(err error) {
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func initLog() {
	// Atomic truncate: Sync an empty tmp file, then Rename it over the
	// log, so the log is never observed half-truncated.
	tmp, err := os.Create(tmpName)
	must(err)
	must(tmp.Sync())
	must(tmp.Close())
	must(os.Rename(tmpName, logName))
}

func commit(f *os.File, seq int64) {
	_, err := f.WriteString(line(seq))
	must(err)
	must(f.Sync())
}

func doWrite() {
	initLog()
	f, err := os.OpenFile(logName, os.O_APPEND|os.O_CREATE|os.O_WRONLY, 0o644)
	must(err)
	defer f.Close()
	for seq := int64(0); seq < commitFirst; seq++ {
		commit(f, seq)
	}
	fmt.Printf("READY %d\n", commitFirst)
	select {}
}

func doRecover() {
	var fold int64
	var count int64
	data, err := os.ReadFile(logName)
	if err == nil {
		for _, raw := range strings.Split(string(data), "\n") {
			trimmed := strings.TrimSpace(raw)
			if trimmed == "" {
				continue
			}
			parts := strings.Split(trimmed, ",")
			if len(parts) != 3 {
				fmt.Fprintf(os.Stderr, "bad record: %q\n", trimmed)
				os.Exit(1)
			}
			seq, e1 := strconv.ParseInt(parts[0], 10, 64)
			val, e2 := strconv.ParseInt(parts[1], 10, 64)
			chk, e3 := strconv.ParseInt(parts[2], 10, 64)
			if e1 != nil || e2 != nil || e3 != nil {
				fmt.Fprintf(os.Stderr, "bad record: %q\n", trimmed)
				os.Exit(1)
			}
			if seq != count {
				fmt.Fprintf(os.Stderr, "seq gap: expected %d, got %d\n", count, seq)
				os.Exit(1)
			}
			if val != value(seq) || chk != checksum(seq, val) {
				fmt.Fprintf(os.Stderr, "checksum mismatch at seq %d\n", seq)
				os.Exit(1)
			}
			fold = (fold + val) % prime
			count++
		}
	} else if !os.IsNotExist(err) {
		must(err)
	}
	if count > total {
		fmt.Fprintf(os.Stderr, "log has %d records, more than TOTAL=%d\n", count, total)
		os.Exit(1)
	}
	f, err := os.OpenFile(logName, os.O_APPEND|os.O_CREATE|os.O_WRONLY, 0o644)
	must(err)
	defer f.Close()
	for seq := count; seq < total; seq++ {
		commit(f, seq)
		fold = (fold + value(seq)) % prime
	}
	must(f.Sync())
	fmt.Println(total)
	fmt.Println(fold)
}

func main() {
	if len(os.Args) < 2 || (os.Args[1] != "write" && os.Args[1] != "recover") {
		fmt.Fprintln(os.Stderr, "usage: durable-checkpoint write|recover")
		os.Exit(2)
	}
	if os.Args[1] == "write" {
		doWrite()
	} else {
		doRecover()
	}
}
