// bounded-async-queue (rust entry) -- a hand-written bounded queue with
// backpressure over blocking threads (Rust std has no async runtime --
// a file would need tokio -- so suspension is a thread park on a
// condvar). Four producers each put PER_PRODUCER items (value
// p * PER_PRODUCER + i, so 0..999,999 exactly once) into a circular
// buffer of CAP slots; a producer whose put finds the buffer full
// waits on not_full until a consumer frees a slot. Two consumers take
// items until the queue is closed and drained, folding a local count
// and sum each. The last producer to finish closes the queue. No
// sleeps: queue throughput is the measure.
//
// Same workload and same output as every other language entry (see the
// task README).

use std::sync::atomic::{AtomicI64, Ordering};
use std::sync::{Arc, Condvar, Mutex};
use std::thread;

const CAP: i64 = 64;
const PRODUCERS: i64 = 4;
const PER_PRODUCER: i64 = 250000;
const CONSUMERS: i64 = 2;

struct QueueState {
    buf: Vec<i64>,
    head: i64,
    count: i64,
    closed: bool,
}

struct BoundedQueue {
    state: Mutex<QueueState>,
    not_full: Condvar,
    not_empty: Condvar,
}

impl BoundedQueue {
    fn new() -> BoundedQueue {
        BoundedQueue {
            state: Mutex::new(QueueState {
                buf: vec![0; CAP as usize],
                head: 0,
                count: 0,
                closed: false,
            }),
            not_full: Condvar::new(),
            not_empty: Condvar::new(),
        }
    }

    fn put(&self, v: i64) {
        let mut state = self.state.lock().expect("queue lock poisoned");
        while state.count == CAP {
            state = self.not_full.wait(state).expect("queue lock poisoned");
        }
        let tail = ((state.head + state.count) % CAP) as usize;
        state.buf[tail] = v;
        state.count += 1;
        drop(state);
        self.not_empty.notify_one();
    }

    fn take(&self) -> i64 {
        let mut state = self.state.lock().expect("queue lock poisoned");
        while state.count == 0 {
            if state.closed {
                return -1;
            }
            state = self.not_empty.wait(state).expect("queue lock poisoned");
        }
        let v = state.buf[state.head as usize];
        state.head = (state.head + 1) % CAP;
        state.count -= 1;
        drop(state);
        self.not_full.notify_one();
        v
    }

    fn close(&self) {
        let mut state = self.state.lock().expect("queue lock poisoned");
        state.closed = true;
        drop(state);
        self.not_empty.notify_all();
    }
}

fn produce(queue: Arc<BoundedQueue>, producers_done: Arc<AtomicI64>, p: i64) {
    for i in 0..PER_PRODUCER {
        queue.put(p * PER_PRODUCER + i);
    }
    if producers_done.fetch_add(1, Ordering::SeqCst) + 1 == PRODUCERS {
        queue.close();
    }
}

fn consume(queue: Arc<BoundedQueue>) -> (i64, i64) {
    let mut count: i64 = 0;
    let mut sum: i64 = 0;
    loop {
        let v = queue.take();
        if v < 0 {
            break;
        }
        count += 1;
        sum += v;
    }
    (count, sum)
}

fn main() {
    let queue = Arc::new(BoundedQueue::new());
    let producers_done = Arc::new(AtomicI64::new(0));

    let mut consumer_handles = Vec::new();
    for _c in 0..CONSUMERS {
        let q = Arc::clone(&queue);
        consumer_handles.push(thread::spawn(move || consume(q)));
    }
    let mut producer_handles = Vec::new();
    for p in 0..PRODUCERS {
        let q = Arc::clone(&queue);
        let done = Arc::clone(&producers_done);
        producer_handles.push(thread::spawn(move || produce(q, done, p)));
    }
    for handle in producer_handles {
        handle.join().expect("producer panicked");
    }

    let mut total_count: i64 = 0;
    let mut total_sum: i64 = 0;
    for handle in consumer_handles {
        let (count, sum) = handle.join().expect("consumer panicked");
        total_count += count;
        total_sum += sum;
    }
    println!("{total_count}\n{total_sum}");
}
