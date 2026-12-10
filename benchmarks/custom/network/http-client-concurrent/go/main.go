// http-client-concurrent (go entry) -- standard library only (net/http).
//
// Build:  go build -o http-client-concurrent-go.exe main.go
// Run:    http-client-concurrent-go.exe <port>
//         (the runner-owned mock server's port)
//
// Workload (identical in every language, see ../README.md):
//   REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
//   (launch 256 goroutines, await all, next wave).  chk(N) =
//   (N*31+7) % 1000003; the expected body is exactly
//   "item-<N>-<chk(N)>".  A mismatch or any error counts as a failure.
//   fold = sum(chk(N) for successes) % 1000000007.
//
// Output (two lines on full success):
//   <success count>
//   fold=<fold>
//   and, only when there were failures, a third line: ERR <failures>
//
// Mechanism: http.Client (transport tuned so 256 pooled connections
// can be kept per host), one goroutine per request per wave, results
// over a buffered channel; a semaphore channel bounds in-flight
// requests to the wave size.

package main

import (
	"fmt"
	"io"
	"net/http"
	"os"
	"strconv"
	"sync"
	"time"
)

const requests = 5000
const wave = 256
const chkMod = 1000003
const foldMod = 1000000007

func chk(n int) int {
	return (n*31 + 7) % chkMod
}

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}
	base := fmt.Sprintf("http://127.0.0.1:%d", port)

	transport := &http.Transport{
		MaxIdleConns:        0,
		MaxIdleConnsPerHost: wave,
		MaxConnsPerHost:     wave,
		IdleConnTimeout:     90 * time.Second,
	}
	client := &http.Client{Transport: transport, Timeout: 10 * time.Second}

	one := func(n int) int {
		resp, err := client.Get(fmt.Sprintf("%s/item?i=%d", base, n))
		if err != nil {
			return -1
		}
		defer resp.Body.Close()
		raw, err := io.ReadAll(resp.Body)
		if err != nil || resp.StatusCode != http.StatusOK {
			return -1
		}
		if string(raw) != fmt.Sprintf("item-%d-%d", n, chk(n)) {
			return -1
		}
		return chk(n)
	}

	count := 0
	errs := 0
	fold := 0
	for start := 0; start < requests; start += wave {
		end := start + wave
		if end > requests {
			end = requests
		}
		sem := make(chan struct{}, wave)
		results := make(chan int, end-start)
		var wg sync.WaitGroup
		for n := start; n < end; n++ {
			wg.Add(1)
			sem <- struct{}{}
			go func(n int) {
				defer wg.Done()
				defer func() { <-sem }()
				results <- one(n)
			}(n)
		}
		wg.Wait()
		close(results)
		for value := range results {
			if value >= 0 {
				count++
				fold = (fold + value) % foldMod
			} else {
				errs++
			}
		}
	}

	fmt.Println(count)
	fmt.Printf("fold=%d\n", fold)
	if errs > 0 {
		fmt.Printf("ERR %d\n", errs)
	}
}
