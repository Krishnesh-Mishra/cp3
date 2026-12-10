// refcount-churn (rust entry) -- ZERO allocation inside the hot loop: 1024
// preallocated Rc objects and a 4096-slot ring of Rc references;
// 8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
// (overwriting drops the previous reference) -> fold read. Rc clone/drop
// are the retain/release operations exercised per iteration. One checksum
// at the end.
//
// Build:  rustc -O main.rs -o refcount-churn.exe
// Run:    refcount-churn.exe
//
// Same workload and same output in every language entry (expected value in
// the task README). The pool and ring are fully preallocated; the loop body
// creates no objects, arrays or collections in any entry.

use std::rc::Rc;

struct Obj {
    id: i64,
    val: i64,
}

fn f1(o: Rc<Obj>) -> Rc<Obj> {
    o
}
fn f2(o: Rc<Obj>) -> Rc<Obj> {
    o
}
fn f3(o: Rc<Obj>) -> Rc<Obj> {
    o
}

fn main() {
    const POOL: i64 = 1024;
    const RING: i64 = 4096;
    const ITER: i64 = 8_000_000;
    const MOD: i64 = 1_000_000_007;

    let mut pool: Vec<Rc<Obj>> = Vec::with_capacity(POOL as usize);
    for i in 0..POOL {
        pool.push(Rc::new(Obj {
            id: i,
            val: (i * 1103515245 + 12345) % 1000003,
        }));
    }
    let mut ring: Vec<Option<Rc<Obj>>> = Vec::with_capacity(RING as usize);
    for _ in 0..RING {
        ring.push(None);
    }

    let mut state: u32 = 123456789;
    let mut total: i64 = 0;
    for iter in 0..ITER {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        let obj = f3(f2(f1(pool[(state % 1024) as usize].clone())));
        ring[(iter % RING) as usize] = Some(obj.clone());
        total = (total + obj.val) % MOD;
        if iter % 1024 == 0 {
            let mut temp: Option<Rc<Obj>> = Some(obj.clone());
            temp = None;
        }
    }
    println!("{}", total);
}
