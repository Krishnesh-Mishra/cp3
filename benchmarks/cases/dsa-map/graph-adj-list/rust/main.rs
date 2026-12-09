use std::cell::RefCell;
use std::rc::Rc;

const VERTICES: i64 = 50000;
const MOD: i64 = 65521;

struct Node {
    id: i64,
    adj: Vec<Rc<RefCell<Node>>>,
    visited: bool,
}

type NodeRef = Rc<RefCell<Node>>;

fn main() {
    let mut nodes: Vec<NodeRef> = Vec::with_capacity(VERTICES as usize);
    for i in 0..VERTICES {
        nodes.push(Rc::new(RefCell::new(Node {
            id: i,
            adj: Vec::new(),
            visited: false,
        })));
    }

    for i in 0..VERTICES {
        let a = nodes[i as usize].clone();
        let targets = [
            (i + 1) % VERTICES,
            (i * 7 + 3) % VERTICES,
            (i * 13 + 29) % VERTICES,
            (i * 31 + 101) % VERTICES,
        ];
        for j in targets {
            if j != i {
                let b = nodes[j as usize].clone();
                a.borrow_mut().adj.push(b.clone());
                b.borrow_mut().adj.push(a.clone());
            }
        }
    }

    let mut total: i64 = 0;
    let mut visited_count: i64 = 0;

    // BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
    {
        let mut queue: Vec<NodeRef> = Vec::new();
        let root = nodes[0].clone();
        root.borrow_mut().visited = true;
        queue.push(root);
        let mut qh: usize = 0;
        while qh < queue.len() {
            let cur = queue[qh].clone();
            let (id, adj) = {
                let b = cur.borrow();
                (b.id, b.adj.clone())
            };
            total = (total * 31 + (id + 1)) % MOD;
            visited_count += 1;
            for nb in adj {
                if !nb.borrow().visited {
                    nb.borrow_mut().visited = true;
                    queue.push(nb);
                }
            }
            qh += 1;
        }
    }

    for n in &nodes {
        n.borrow_mut().visited = false;
    }

    // Iterative DFS from nodes[0]: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    {
        let mut stack: Vec<NodeRef> = Vec::new();
        let root = nodes[0].clone();
        root.borrow_mut().visited = true;
        stack.push(root);
        while let Some(cur) = stack.pop() {
            let (id, adj) = {
                let b = cur.borrow();
                (b.id, b.adj.clone())
            };
            total = (total * 31 + (id + 1)) % MOD;
            visited_count += 1;
            for nb in adj {
                if !nb.borrow().visited {
                    nb.borrow_mut().visited = true;
                    stack.push(nb);
                }
            }
        }
    }

    let _ = visited_count;
    println!("{VERTICES}\n{total}");
}
