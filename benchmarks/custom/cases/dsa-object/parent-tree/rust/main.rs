use std::cell::RefCell;
use std::rc::{Rc, Weak};

const DEPTH: i64 = 14;
const PASSES: i64 = 4;
const MOD: i64 = 65521;

struct Node {
    value: i64,
    parent: Option<Weak<RefCell<Node>>>,
    left: Option<Rc<RefCell<Node>>>,
    right: Option<Rc<RefCell<Node>>>,
}

type Link = Rc<RefCell<Node>>;

fn build(depth: i64, parent: Option<Weak<RefCell<Node>>>, idx: i64) -> Link {
    let node = Rc::new(RefCell::new(Node {
        value: ((idx * 31 + 7) % 10007) + 1,
        parent,
        left: None,
        right: None,
    }));
    if depth > 0 {
        let left = build(depth - 1, Some(Rc::downgrade(&node)), idx * 2);
        node.borrow_mut().left = Some(left);
        let right = build(depth - 1, Some(Rc::downgrade(&node)), idx * 2 + 1);
        node.borrow_mut().right = Some(right);
    }
    node
}

fn visit(node: &Link, mut total: i64) -> i64 {
    total = (total * 31 + node.borrow().value) % MOD;
    let mut weak = node.borrow().parent.clone();
    while let Some(w) = weak {
        if let Some(p) = w.upgrade() {
            total = (total * 31 + p.borrow().value) % MOD;
            weak = p.borrow().parent.clone();
        } else {
            break;
        }
    }
    let left = node.borrow().left.clone();
    if let Some(left) = left {
        total = visit(&left, total);
    }
    let right = node.borrow().right.clone();
    if let Some(right) = right {
        total = visit(&right, total);
    }
    total
}

fn main() {
    let root = build(DEPTH, None, 1);
    let mut total: i64 = 0;
    for _pass in 0..PASSES {
        total = visit(&root, total);
    }
    println!("32767\n{total}");
}
