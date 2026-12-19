// bounded-async-queue (go entry) -- a hand-written bounded queue with
// backpressure over goroutines parked on sync.Cond (the same blocking
// suspension the C++/Rust/Java entries use; a buffered channel would be
// another mechanism, so the queue below is written out like the
// others). Four producers each put PER_PRODUCER items (value
// p*PER_PRODUCER+i, so 0..999,999 exactly once) into a circular buffer
// of CAP slots; a producer whose put finds the buffer full waits until
// a consumer frees a slot. Two consumers take items until the queue is
// closed and drained, folding a local count and sum each. The last
// producer to finish closes the queue. No sleeps: queue throughput is
// the measure.
//
// Same workload and same output as every other language entry (see the
// task README).
package main

import (
	"fmt"
	"sync"
	"sync/atomic"
)

const (
	capacity     = 64
	producers    = 4
	perProducer  = 250000
	consumers    = 2
)

type boundedQueue struct {
	mutex        sync.Mutex
	notFull      *sync.Cond
	notEmpty     *sync.Cond
	buf          []int64
	head         int64
	count        int64
	closed       bool
}

func newBoundedQueue() *boundedQueue {
	queue := &boundedQueue{buf: make([]int64, capacity)}
	queue.notFull = sync.NewCond(&queue.mutex)
	queue.notEmpty = sync.NewCond(&queue.mutex)
	return queue
}

func (queue *boundedQueue) put(v int64) {
	queue.mutex.Lock()
	for queue.count == capacity {
		queue.notFull.Wait()
	}
	queue.buf[(queue.head+queue.count)%capacity] = v
	queue.count++
	queue.mutex.Unlock()
	queue.notEmpty.Signal()
}

func (queue *boundedQueue) take() int64 {
	queue.mutex.Lock()
	for queue.count == 0 {
		if queue.closed {
			queue.mutex.Unlock()
			return -1
		}
		queue.notEmpty.Wait()
	}
	v := queue.buf[queue.head]
	queue.head = (queue.head + 1) % capacity
	queue.count--
	queue.mutex.Unlock()
	queue.notFull.Signal()
	return v
}

func (queue *boundedQueue) close() {
	queue.mutex.Lock()
	queue.closed = true
	queue.mutex.Unlock()
	queue.notEmpty.Broadcast()
}

func produce(queue *boundedQueue, producersDone *atomic.Int64, p int64) {
	for i := int64(0); i < perProducer; i++ {
		queue.put(p*perProducer + i)
	}
	if producersDone.Add(1) == producers {
		queue.close()
	}
}

func consume(queue *boundedQueue, c int64, counts []int64, sums []int64) {
	var count int64
	var sum int64
	for {
		v := queue.take()
		if v < 0 {
			break
		}
		count++
		sum += v
	}
	counts[c] = count
	sums[c] = sum
}

func main() {
	queue := newBoundedQueue()
	var producersDone atomic.Int64
	counts := make([]int64, consumers)
	sums := make([]int64, consumers)

	var group sync.WaitGroup
	for c := int64(0); c < consumers; c++ {
		group.Add(1)
		go func(c int64) {
			defer group.Done()
			consume(queue, c, counts, sums)
		}(c)
	}
	for p := int64(0); p < producers; p++ {
		group.Add(1)
		go func(p int64) {
			defer group.Done()
			produce(queue, &producersDone, p)
		}(p)
	}
	group.Wait()

	var totalCount int64
	var totalSum int64
	for c := int64(0); c < consumers; c++ {
		totalCount += counts[c]
		totalSum += sums[c]
	}
	fmt.Println(totalCount)
	fmt.Println(totalSum)
}
