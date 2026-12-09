const NODES: i32 = 500_000;
const PASSES: i32 = 4;
const MOD: i32 = 65521;

struct Node {
    value: i32,
    next: Option<Box<Node>>,
}

fn build() -> Option<Box<Node>> {
    let mut head: Option<Box<Node>> = None;
    let mut tail: &mut Option<Box<Node>> = &mut head;
    for i in 0..NODES {
        *tail = Some(Box::new(Node {
            value: ((i * 31 + 7) % 10007) + 1,
            next: None,
        }));
        tail = &mut tail.as_mut().unwrap().next;
    }
    head
}

fn fold(head: &Option<Box<Node>>) -> i32 {
    let mut hash: i32 = 0;
    let mut cur = head.as_deref();
    while let Some(node) = cur {
        hash = (hash * 31 + node.value) % MOD;
        cur = node.next.as_deref();
    }
    hash
}

fn reverse(mut head: Option<Box<Node>>) -> Option<Box<Node>> {
    let mut prev: Option<Box<Node>> = None;
    while let Some(mut node) = head.take() {
        let next = node.next.take();
        node.next = prev;
        prev = Some(node);
        head = next;
    }
    prev
}

fn main() {
    let mut head = build();
    let mut total: i32 = 0;
    for _pass in 0..PASSES {
        total = (total * 31 + fold(&head)) % MOD;
        head = reverse(head);
        total = (total * 31 + fold(&head)) % MOD;
    }
    println!("{NODES}\n{total}");
    // A deep Box chain drops recursively and overflows the stack;
    // dismantle it one node at a time instead.
    while let Some(mut node) = head.take() {
        head = node.next.take();
    }
}
