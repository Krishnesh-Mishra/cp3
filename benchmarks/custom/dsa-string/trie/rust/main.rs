use std::cell::RefCell;
use std::rc::Rc;

const WORDS: i64 = 50000;
const LEN: i64 = 8;
const MOD: i64 = 65521;

struct Node {
    ch: i64,
    child: Option<Rc<RefCell<Node>>>,
    sibling: Option<Rc<RefCell<Node>>>,
    terminal: bool,
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn find_child(start: &Option<Rc<RefCell<Node>>>, code: i64) -> Option<Rc<RefCell<Node>>> {
    let mut cur = start.clone();
    while let Some(node) = cur {
        if node.borrow().ch == code {
            return Some(node);
        }
        cur = node.borrow().sibling.clone();
    }
    None
}

fn append_child(parent: &Rc<RefCell<Node>>, node: Rc<RefCell<Node>>) {
    let first = parent.borrow().child.clone();
    match first {
        None => {
            parent.borrow_mut().child = Some(node);
        }
        Some(mut cur) => loop {
            let next = cur.borrow().sibling.clone();
            match next {
                Some(sibling) => {
                    cur = sibling;
                }
                None => {
                    cur.borrow_mut().sibling = Some(node);
                    break;
                }
            }
        },
    }
}

fn set_terminal(node: &Rc<RefCell<Node>>) {
    node.borrow_mut().terminal = true;
}

fn main() {
    let root = Rc::new(RefCell::new(Node {
        ch: -1,
        child: None,
        sibling: None,
        terminal: false,
    }));
    let mut node_count: i64 = 0;

    let mut r: u64 = 12345;
    for _w in 0..WORDS {
        let mut cur = root.clone();
        let mut final_node = root.clone();
        for _p in 0..LEN {
            r = xs_next(r);
            let code = (r % 26) as i64;
            let found = {
                let start = cur.borrow().child.clone();
                find_child(&start, code)
            };
            match found {
                Some(node) => {
                    cur = node;
                }
                None => {
                    let node = Rc::new(RefCell::new(Node {
                        ch: code,
                        child: None,
                        sibling: None,
                        terminal: false,
                    }));
                    node_count += 1;
                    append_child(&cur, node.clone());
                    cur = node;
                }
            }
            final_node = cur.clone();
        }
        set_terminal(&final_node);
    }

    let mut total: i64 = 0;

    r = 12345;
    for _w in 0..WORDS {
        let mut cur = root.clone();
        let mut alive = true;
        let mut last_code: i64 = 0;
        for _p in 0..LEN {
            r = xs_next(r);
            let code = (r % 26) as i64;
            last_code = code;
            if alive {
                let found = {
                    let start = cur.borrow().child.clone();
                    find_child(&start, code)
                };
                match found {
                    Some(node) => {
                        cur = node;
                    }
                    None => {
                        alive = false;
                    }
                }
            }
        }
        let found_word = alive && cur.borrow().terminal;
        total = (total * 31 + if found_word { 1 } else { 0 }) % MOD;
        total = (total * 31 + last_code) % MOD;
    }

    r = 12345;
    for _w in 0..WORDS {
        let mut cur = root.clone();
        let mut alive = true;
        let mut last_code: i64 = 0;
        for p in 0..LEN {
            r = xs_next(r);
            let mut code = (r % 26) as i64;
            if p == LEN - 1 {
                code = (code + 1) % 26;
            }
            last_code = code;
            if alive {
                let found = {
                    let start = cur.borrow().child.clone();
                    find_child(&start, code)
                };
                match found {
                    Some(node) => {
                        cur = node;
                    }
                    None => {
                        alive = false;
                    }
                }
            }
        }
        let found_word = alive && cur.borrow().terminal;
        total = (total * 31 + if found_word { 1 } else { 0 }) % MOD;
        total = (total * 31 + last_code) % MOD;
    }

    println!("{node_count}\n{total}");
}
