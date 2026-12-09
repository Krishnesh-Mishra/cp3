import std;

const VERTICES: i64 = 50000;
const MOD: i64 = 65521;

struct Node {
    id: i64,
    adj: i64[..8],
    visited: bool,
}

var pool: Node[>..] = [];

fn link(a: i64, b: i64) {
    pool[a].adj.push(b);
    pool[b].adj.push(a);
}

fn main() {
    for i in VERTICES {
        let idx: i64 = i;
        pool.push(Node { id: idx, adj: [], visited: false });
    }

    for i in VERTICES {
        let idx: i64 = i;
        let j0: i64 = (idx + 1) % VERTICES;
        if j0 != idx { link(idx, j0); }
        let j1: i64 = (idx * 7 + 3) % VERTICES;
        if j1 != idx { link(idx, j1); }
        let j2: i64 = (idx * 13 + 29) % VERTICES;
        if j2 != idx { link(idx, j2); }
        let j3: i64 = (idx * 31 + 101) % VERTICES;
        if j3 != idx { link(idx, j3); }
    }

    var total: i64 = 0;
    var visited_count: i64 = 0;

    // BFS from pool[0]: mark visited when enqueued, fold when dequeued.
    {
        var queue: i64[>..] = [];
        pool[0].visited = true;
        queue.push(0);
        var qh: i64 = 0;
        while qh < queue.len {
            let cur: i64 = queue[qh];
            total = (total * 31 + (pool[cur].id + 1)) % MOD;
            visited_count += 1;
            for k in pool[cur].adj.len {
                let nb: i64 = pool[cur].adj[k];
                if !pool[nb].visited {
                    pool[nb].visited = true;
                    queue.push(nb);
                }
            }
            qh += 1;
        }
    }

    for i in VERTICES {
        let idx: i64 = i;
        pool[idx].visited = false;
    }

    // Iterative DFS from pool[0]: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    // sp is the logical stack size over the stack array.
    {
        var stack: i64[>..] = [];
        var sp: i64 = 0;
        pool[0].visited = true;
        stack.push(0);
        sp = 1;
        while sp > 0 {
            sp -= 1;
            let cur: i64 = stack[sp];
            total = (total * 31 + (pool[cur].id + 1)) % MOD;
            visited_count += 1;
            for k in pool[cur].adj.len {
                let nb: i64 = pool[cur].adj[k];
                if !pool[nb].visited {
                    pool[nb].visited = true;
                    if sp < stack.len {
                        stack[sp] = nb;
                    } else {
                        stack.push(nb);
                    }
                    sp += 1;
                }
            }
        }
    }

    print(VERTICES);
    print(total);
}
