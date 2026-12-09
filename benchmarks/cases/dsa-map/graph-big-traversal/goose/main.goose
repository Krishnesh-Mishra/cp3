import std;

const VERTICES: i64 = 200000;
const MOD: i64 = 65521;

struct Row {
    adj: i64[..16],
}

var pool: Row[>..] = [];

fn link(a: i64, b: i64) {
    pool[a].adj.push(b);
    pool[b].adj.push(a);
}

fn main() {
    for i in VERTICES {
        pool.push(Row { adj: [] });
    }

    var visited: bool[>..] = [];
    for i in VERTICES {
        visited.push(false);
    }

    // Undirected edges, appended in the same order in every entry.
    for i in VERTICES {
        let idx: i64 = i;
        let j0: i64 = (idx + 1) % VERTICES;
        if j0 != idx { link(idx, j0); }
        let j1: i64 = (idx * 3 + 7) % VERTICES;
        if j1 != idx { link(idx, j1); }
        let j2: i64 = (idx * 7 + 3) % VERTICES;
        if j2 != idx { link(idx, j2); }
        let j3: i64 = (idx * 13 + 29) % VERTICES;
        if j3 != idx { link(idx, j3); }
        let j4: i64 = (idx * 31 + 101) % VERTICES;
        if j4 != idx { link(idx, j4); }
    }

    var total: i64 = 0;
    var visited_count: i64 = 0;

    // BFS from 0: mark visited when enqueued, fold when dequeued.
    {
        var queue: i64[>..] = [];
        visited[0] = true;
        queue.push(0);
        var qh: i64 = 0;
        while qh < queue.len {
            let cur: i64 = queue[qh];
            total = (total * 31 + (cur + 1)) % MOD;
            visited_count += 1;
            for k in pool[cur].adj.len {
                let nb: i64 = pool[cur].adj[k];
                if !visited[nb] {
                    visited[nb] = true;
                    queue.push(nb);
                }
            }
            qh += 1;
        }
    }

    for i in VERTICES {
        let idx: i64 = i;
        visited[idx] = false;
    }

    // Iterative DFS from 0: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    // sp is the logical stack size over the stack array.
    {
        var stack: i64[>..] = [];
        var sp: i64 = 0;
        visited[0] = true;
        stack.push(0);
        sp = 1;
        while sp > 0 {
            sp -= 1;
            let cur: i64 = stack[sp];
            total = (total * 31 + (cur + 1)) % MOD;
            visited_count += 1;
            for k in pool[cur].adj.len {
                let nb: i64 = pool[cur].adj[k];
                if !visited[nb] {
                    visited[nb] = true;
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

    for i in VERTICES {
        let idx: i64 = i;
        visited[idx] = false;
    }

    // Components pass: BFS (same queue discipline, no folding) from every
    // unvisited start node; fold the component count once at the end.
    var components: i64 = 0;
    for i in VERTICES {
        let s: i64 = i;
        if !visited[s] {
            components += 1;
            var queue: i64[>..] = [];
            visited[s] = true;
            queue.push(s);
            var qh: i64 = 0;
            while qh < queue.len {
                let cur: i64 = queue[qh];
                for k in pool[cur].adj.len {
                    let nb: i64 = pool[cur].adj[k];
                    if !visited[nb] {
                        visited[nb] = true;
                        queue.push(nb);
                    }
                }
                qh += 1;
            }
        }
    }
    total = (total * 31 + components) % MOD;

    print(VERTICES);
    print(total);
}
