// subprocess-streaming (go entry) -- 96 concurrent-batch child processes.
//
// Build:  go build -o subprocess-streaming.exe main.go
// Run:    subprocess-streaming.exe
//
// Same workload, tokens, batching, fold definitions and output line in every
// language entry (see ../README.md).
//
// Mechanism: os/exec with a per-stream folding writer as Cmd.Stdout /
// Cmd.Stderr. exec copies each pipe in its own goroutine and folds bytes as
// they arrive; Cmd.Wait returns only after that copying is done, so the
// totals are complete when a batch is joined. Windows suite machine: token
// children are spelled through cmd /c; the sleeper is the ping executable
// spawned directly, for the orphan reason documented in ../README.md.
package main

import (
	"errors"
	"fmt"
	"os"
	"os/exec"
	"time"
)

const (
	batches = 6
	batch   = 16
)

// folder is one stream's running totals. Each instance is written by exactly
// one exec copying goroutine, so it needs no lock.
type folder struct {
	bytes int64
	fold  int64
}

func (f *folder) Write(p []byte) (int, error) {
	f.bytes += int64(len(p))
	for _, b := range p {
		if b != 13 && b != 10 { // CR/LF terminator is not a token byte
			f.fold += int64(b)
		}
	}
	return len(p), nil
}

type child struct {
	cmd *exec.Cmd
	out folder
	err folder
	code int
}

func run() error {
	var stdoutBytes, stderrBytes, byteFold, exit3Count int64

	for b := 0; b < batches; b++ {
		children := make([]*child, 0, batch)
		startErr := error(nil)
		for i := 0; i < batch; i++ {
			g := b*batch + i
			script := fmt.Sprintf("echo tok%d", g)
			if g%2 != 0 {
				script = fmt.Sprintf("echo tok%d>&2&exit 3", g)
			}
			c := &child{cmd: exec.Command("cmd", "/c", script)}
			c.cmd.Stdout = &c.out
			c.cmd.Stderr = &c.err
			if err := c.cmd.Start(); err != nil {
				startErr = err
				break
			}
			children = append(children, c)
		}
		if startErr != nil {
			for _, c := range children {
				_ = c.cmd.Process.Kill()
			}
			for _, c := range children {
				_ = c.cmd.Wait()
			}
			return startErr
		}

		for _, c := range children {
			waitErr := c.cmd.Wait()
			if waitErr != nil {
				var exitErr *exec.ExitError
				if !errors.As(waitErr, &exitErr) {
					return waitErr
				}
				c.code = c.cmd.ProcessState.ExitCode()
			}
			stdoutBytes += c.out.bytes
			stderrBytes += c.err.bytes
			byteFold += c.out.fold + c.err.fold
			if c.code == 3 {
				exit3Count++
			}
		}
	}

	// Sleeper: nil Stdout/Stderr connects the child to the null device.
	sleeper := exec.Command("ping", "-n", "30", "127.0.0.1")
	if err := sleeper.Start(); err != nil {
		return err
	}
	time.Sleep(50 * time.Millisecond)
	_ = sleeper.Process.Kill()
	_ = sleeper.Wait()
	killedNonzero := int64(0)
	if sleeper.ProcessState.ExitCode() != 0 {
		killedNonzero = 1
	}

	fmt.Printf("stdout_bytes=%d stderr_bytes=%d byte_fold=%d exit3_count=%d killed_nonzero=%d\n",
		stdoutBytes, stderrBytes, byteFold, exit3Count, killedNonzero)
	return nil
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
