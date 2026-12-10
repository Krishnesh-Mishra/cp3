// bounded-async-queue (js entry) -- a hand-written bounded queue with
// backpressure over promises. Four producers each put PER_PRODUCER
// items (value p * PER_PRODUCER + i, so 0..999,999 exactly once) into a
// circular buffer of CAP slots; a producer whose put finds the buffer
// full suspends on a waiter promise until a consumer frees a slot. Two
// consumers take items until the queue is closed and drained, folding a
// local count and sum each. The last producer to finish closes the
// queue; the last consumer to finish resolves the done promise the
// main body awaits. No sleeps/timers: queue throughput is the measure.
//
// Same workload and same output as every other language entry (see the
// task README).

const CAP = 64;
const PRODUCERS = 4;
const PER_PRODUCER = 250000;
const CONSUMERS = 2;

class BoundedQueue {
  constructor() {
    this.buf = new Array(CAP).fill(0);
    this.head = 0;
    this.count = 0;
    this.closed = false;
    this.putWaiters = [];
    this.getWaiters = [];
  }

  wakeOne(waiters) {
    const wake = waiters.shift();
    wake(0);
  }

  async put(v) {
    while (this.count == CAP) {
      const { promise, resolve } = Promise.withResolvers();
      this.putWaiters.push(resolve);
      await promise;
    }
    const tail = (this.head + this.count) % CAP;
    this.buf[tail] = v;
    this.count = this.count + 1;
    if (this.getWaiters.length > 0) {
      this.wakeOne(this.getWaiters);
    }
  }

  async take() {
    while (this.count == 0) {
      if (this.closed) return -1;
      const { promise, resolve } = Promise.withResolvers();
      this.getWaiters.push(resolve);
      await promise;
    }
    const v = this.buf[this.head];
    this.head = (this.head + 1) % CAP;
    this.count = this.count - 1;
    if (this.putWaiters.length > 0) {
      this.wakeOne(this.putWaiters);
    }
    return v;
  }

  close() {
    this.closed = true;
    while (this.getWaiters.length > 0) {
      this.wakeOne(this.getWaiters);
    }
  }
}

const queue = new BoundedQueue();
const done = Promise.withResolvers();

let producersDone = 0;
let consumersDone = 0;
const counts = new Array(CONSUMERS).fill(0);
const sums = new Array(CONSUMERS).fill(0);

async function produce(p) {
  for (let i = 0; i < PER_PRODUCER; i++) {
    await queue.put(p * PER_PRODUCER + i);
  }
  producersDone = producersDone + 1;
  if (producersDone == PRODUCERS) {
    queue.close();
  }
}

async function consume(c) {
  let count = 0;
  let sum = 0;
  while (true) {
    const v = await queue.take();
    if (v < 0) break;
    count = count + 1;
    sum = sum + v;
  }
  counts[c] = count;
  sums[c] = sum;
  consumersDone = consumersDone + 1;
  if (consumersDone == CONSUMERS) {
    done.resolve(0);
  }
}

for (let c = 0; c < CONSUMERS; c++) {
  consume(c);
}

for (let p = 0; p < PRODUCERS; p++) {
  produce(p);
}

await done.promise;

let totalCount = 0;
let totalSum = 0;
for (let k = 0; k < CONSUMERS; k++) {
  totalCount = totalCount + counts[k];
  totalSum = totalSum + sums[k];
}

console.log(totalCount);
console.log(totalSum);
