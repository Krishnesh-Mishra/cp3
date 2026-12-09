const VERTICES = 50000;
const MOD = 65521;

class Node {
    constructor(id) {
        this.id = id;
        this.adj = [];
        this.visited = false;
    }
}

const nodes = [];
for (let i = 0; i < VERTICES; ++i) {
    nodes.push(new Node(i));
}

for (let i = 0; i < VERTICES; ++i) {
    const a = nodes[i];
    const targets = [(i + 1) % VERTICES, (i * 7 + 3) % VERTICES, (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES];
    for (const j of targets) {
        if (j !== i) {
            const b = nodes[j];
            a.adj.push(b);
            b.adj.push(a);
        }
    }
}

let total = 0;
let visitedCount = 0;

// BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
{
    const queue = [];
    const root = nodes[0];
    root.visited = true;
    queue.push(root);
    let qh = 0;
    while (qh < queue.length) {
        const cur = queue[qh];
        total = (total * 31 + (cur.id + 1)) % MOD;
        visitedCount++;
        for (const nb of cur.adj) {
            if (!nb.visited) {
                nb.visited = true;
                queue.push(nb);
            }
        }
        qh++;
    }
}

for (const n of nodes) {
    n.visited = false;
}

// Iterative DFS from nodes[0]: mark visited on push, fold on pop;
// neighbours are pushed in adj order, so they pop in reverse.
{
    const stack = [];
    const root = nodes[0];
    root.visited = true;
    stack.push(root);
    while (stack.length > 0) {
        const cur = stack.pop();
        total = (total * 31 + (cur.id + 1)) % MOD;
        visitedCount++;
        for (const nb of cur.adj) {
            if (!nb.visited) {
                nb.visited = true;
                stack.push(nb);
            }
        }
    }
}

console.log(VERTICES);
console.log(total);
