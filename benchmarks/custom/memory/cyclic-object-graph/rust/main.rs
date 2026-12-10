use std::cell::RefCell;
use std::rc::{Rc, Weak};

const RINGS: i64 = 250;
const NODES: i64 = 2000;
const STEPS: i64 = 3 * NODES + 7;
const MOD: i64 = 65521;

// Rust entry: `next` is a strong Rc chain; the ring-closing back-edge
// is the head's weak `prev` pointer to the last node (the idiomatic
// weak back-edge, cf. parent-tree). A strong Rc cycle would leak by
// design. The walker wraps to the head handle it already holds when
// `next` is None at the last node, visiting exactly the same
// sequence as the strong-ring entries.
// `id` is stored per the shared node shape; the checksum folds `val`.
#[allow(dead_code)]
struct Node {
    id: i64,
    val: i64,
    next: Option<Link>,
    prev: Option<Weak<RefCell<Node>>>,
}

type Link = Rc<RefCell<Node>>;

fn build(ring: i64) -> Link {
    let first_id = ring * NODES;
    let head = Rc::new(RefCell::new(Node {
        id: first_id,
        val: first_id % 97,
        next: None,
        prev: None,
    }));
    let mut tail = head.clone();
    for pos in 1..NODES {
        let id = ring * NODES + pos;
        let node = Rc::new(RefCell::new(Node {
            id,
            val: id % 97,
            next: None,
            prev: Some(Rc::downgrade(&tail)),
        }));
        tail.borrow_mut().next = Some(node.clone());
        tail = node;
    }
    head.borrow_mut().prev = Some(Rc::downgrade(&tail));
    head
}

fn walk(head: &Link, mut total: i64) -> i64 {
    let mut cur = head.clone();
    for _step in 0..STEPS {
        total = (total + cur.borrow().val) % MOD;
        let nxt = cur.borrow().next.clone();
        cur = match nxt {
            Some(n) => n,
            None => head.clone(),
        };
    }
    total
}

fn main() {
    let mut total: i64 = 0;
    let mut steps: i64 = 0;
    for ring in 0..RINGS {
        let mut slot: Option<Link> = Some(build(ring));
        if let Some(head) = slot.as_ref() {
            total = walk(head, total);
        }
        steps += STEPS;
        // Slot = null: drop the strong head reference to the ring.
        drop(slot.take());
    }
    println!("{total}\n{steps}");
}
