const VERTICES = 200000;
const MOD = 65521;

const adj = [];
for (let i = 0; i < VERTICES; ++i) {
    adj.push([]);
}
const visited = new Array(VERTICES).fill(false);

// Undirected edges, appended in the same order in every entry.
for (let i = 0; i < VERTICES; ++i) {
    const targets = [(i + 1) % VERTICES, (i * 3 + 7) % VERTICES, (i * 7 + 3) % VERTICES, (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES];
    for (const j of targets) {
        if (j !== i) {
            adj[i].push(j);
            adj[j].push(i);
        }
    }
}

let total = 0;
let visitedCount = 0;

// BFS from 0: mark visited when enqueued, fold when dequeued.
{
    const queue = [];
    visited[0] = true;
    queue.push(0);
    let qh = 0;
    while (qh < queue.length) {
        const cur = queue[qh];
        total = (total * 31 + (cur + 1)) % MOD;
        visitedCount++;
        for (const nb of adj[cur]) {
            if (!visited[nb]) {
                visited[nb] = true;
                queue.push(nb);
            }
        }
        qh++;
    }
}

for (let i = 0; i < VERTICES; ++i) {
    visited[i] = false;
}

// Iterative DFS from 0: mark visited on push, fold on pop;
// neighbours are pushed in adj order, so they pop in reverse.
{
    const stack = [];
    visited[0] = true;
    stack.push(0);
    while (stack.length > 0) {
        const cur = stack.pop();
        total = (total * 31 + (cur + 1)) % MOD;
        visitedCount++;
        for (const nb of adj[cur]) {
            if (!visited[nb]) {
                visited[nb] = true;
                stack.push(nb);
            }
        }
    }
}

for (let i = 0; i < VERTICES; ++i) {
    visited[i] = false;
}

// Components pass: BFS (same queue discipline, no folding) from every
// unvisited start node; fold the component count once at the end.
let components = 0;
for (let s = 0; s < VERTICES; ++s) {
    if (!visited[s]) {
        components++;
        const queue = [];
        visited[s] = true;
        queue.push(s);
        let qh = 0;
        while (qh < queue.length) {
            const cur = queue[qh];
            for (const nb of adj[cur]) {
                if (!visited[nb]) {
                    visited[nb] = true;
                    queue.push(nb);
                }
            }
            qh++;
        }
    }
}
total = (total * 31 + components) % MOD;

console.log(VERTICES);
console.log(total);
