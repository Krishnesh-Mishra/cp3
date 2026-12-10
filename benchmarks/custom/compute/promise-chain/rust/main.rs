// promise-chain (rust entry) -- a 2,000,000-link chained-future drive.
//
// Build:  rustc -C opt-level=3 -o promise-chain.exe main.rs
// Run:    promise-chain.exe
//
// Rust std has no promise with then() and no executor, so this entry
// hand-rolls a minimal Future with the same shape as the C++, Go and Python
// hand-rolled entries: then() queues the continuation (fn, next future) on
// this future and returns the next future without running anything. The
// loop below calls then() CHAIN times, building the whole chain of pending
// futures before anything runs; resolve(0) on the head then drives every
// queued continuation iteratively with an explicit worklist instead of
// nested poll() calls (a Box<dyn Future> chain polled from the tail would
// recurse one poll frame per link and overflow the stack long before
// 2,000,000 links; the worklist below keeps the depth in heap data, and
// each future's continuation list is taken out and cleared as the drive
// passes it, so the chain of Rc links is severed link by link instead of
// being dropped recursively). Awaiting the tail is reading its value after
// the drive.
//
// Every continuation takes the previous value v, counts one side-effect
// increment, and returns v + 1.
//
// The output is identical to every other language entry (see ../README.md).

use std::cell::{Cell, RefCell};
use std::collections::VecDeque;
use std::rc::Rc;

const CHAIN: i64 = 2_000_000;

type Continuation = Rc<dyn Fn(i64) -> i64>;
type FutureRef = Rc<RefCell<Future>>;

// Future is a minimal queueing future: then() queues, resolve() drives.
struct Future {
    done: bool,
    value: i64,
    continuations: Vec<(Continuation, FutureRef)>,
}

impl Future {
    fn new() -> FutureRef {
        Rc::new(RefCell::new(Future {
            done: false,
            value: 0,
            continuations: Vec::new(),
        }))
    }

    fn then(future: &FutureRef, fn_: Continuation) -> FutureRef {
        let next = Future::new();
        future
            .borrow_mut()
            .continuations
            .push((fn_, next.clone()));
        next
    }

    fn resolve(future: &FutureRef, value: i64) {
        {
            let mut head = future.borrow_mut();
            head.value = value;
            head.done = true;
        }
        let mut queue: VecDeque<FutureRef> = VecDeque::new();
        queue.push_back(future.clone());
        while let Some(current) = queue.pop_front() {
            let continuations = std::mem::take(&mut current.borrow_mut().continuations);
            for (fn_, next) in continuations {
                let input = current.borrow().value;
                let output = fn_(input);
                {
                    let mut next_future = next.borrow_mut();
                    next_future.value = output;
                    next_future.done = true;
                }
                queue.push_back(next);
            }
        }
    }
}

fn main() {
    let side = Rc::new(Cell::new(0i64));
    let step_side = Rc::clone(&side);
    let step: Continuation = Rc::new(move |v: i64| {
        step_side.set(step_side.get() + 1);
        v + 1
    });

    let head = Future::new();
    let mut p = head.clone();
    for _ in 0..CHAIN {
        p = Future::then(&p, Rc::clone(&step));
    }

    Future::resolve(&head, 0);

    println!("final={}", p.borrow().value);
    println!("side={}", side.get());
}
