struct Node {
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}
fn build(depth: usize) -> Box<Node> {
    let child = || (depth > 0).then(|| build(depth - 1));
    Box::new(Node {
        left: child(),
        right: child(),
    })
}
fn count(node: &Node) -> usize {
    1 + node.left.as_deref().map_or(0, count) + node.right.as_deref().map_or(0, count)
}
fn main() {
    let max = std::env::args()
        .nth(1)
        .unwrap()
        .parse::<usize>()
        .unwrap()
        .max(6);
    let stretch = max + 1;
    println!(
        "stretch tree of depth {stretch}\t check: {}",
        count(&build(stretch))
    );
    let long = build(max);
    for depth in (4..=max).step_by(2) {
        let iterations = 1usize << (max - depth + 4);
        let sum: usize = (0..iterations).map(|_| count(&build(depth))).sum();
        println!("{iterations}\t trees of depth {depth}\t check: {sum}");
    }
    println!("long lived tree of depth {max}\t check: {}", count(&long));
}
