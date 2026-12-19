use std::cell::Cell;
use std::rc::Rc;

const LISTENERS: i64 = 20000;
const ROUNDS: i64 = 1000;
const MOD: i64 = 65521;

struct Emitter {
    lists: [Vec<Box<dyn FnMut(i64)>>; 4],
}

impl Emitter {
    fn new() -> Emitter {
        Emitter {
            lists: [Vec::new(), Vec::new(), Vec::new(), Vec::new()],
        }
    }

    fn on(&mut self, code: usize, listener: Box<dyn FnMut(i64)>) {
        self.lists[code].push(listener);
    }

    fn emit(&mut self, code: usize, payload: i64) {
        for listener in &mut self.lists[code] {
            listener(payload);
        }
    }
}

// The shared total travels as an Rc<Cell<i64>>: each factory closure
// captures its own k by move plus a clone of the Rc, and folds through
// the Cell. This is the Rust spelling of the shared mutable total the
// other entries capture directly.
fn make_listener(k: i64, total: Rc<Cell<i64>>) -> Box<dyn FnMut(i64)> {
    Box::new(move |payload| {
        let current = total.get();
        total.set((current * 31 + (payload + k)) % MOD);
    })
}

fn main() {
    let total: Rc<Cell<i64>> = Rc::new(Cell::new(0));
    let mut emitter = Emitter::new();
    for k in 0..LISTENERS {
        let code = (k % 4) as usize;
        emitter.on(code, make_listener(k, Rc::clone(&total)));
    }
    for r in 0..ROUNDS {
        for code in 0..4usize {
            emitter.emit(code, r);
        }
    }
    println!("{LISTENERS}\n{}", total.get());
}
