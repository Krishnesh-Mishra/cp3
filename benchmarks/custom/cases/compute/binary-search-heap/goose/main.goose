import std;

// binary-search-heap (goose entry) -- three phases folded into one
// running total: hand binary searches over a fixed even-key array,
// push/pop of a hand max-heap, then Dijkstra over a directed graph
// driven by a hand min-heap. Same workload and same output as the
// C++, Rust, Go, Java, JavaScript, Python and cp3 entries. Goose has
// no references, so the graph nodes live in a pool struct array whose
// adjTo/adjW lists hold pool indices (the graph-adj-list pattern);
// the heap arrays and the last popped (dist, node) pair are globals.

const SORTED_N: i64 = 500000;
const SEARCHES: i64 = 200000;
const HEAP_N: i64 = 200000;
const VERTICES: i64 = 20000;
const MOD: i64 = 65521;
const INF: i64 = 1000000000;

struct Node {
    adjTo: i64[..4],
    adjW: i64[..4],
}

var pool: Node[>..] = [];
var heap: i64[>..] = [];
var pqD: i64[>..] = [];
var pqN: i64[>..] = [];
var g_pop_d: i64 = 0;
var g_pop_u: i64 = 0;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

// Hand-written 0-indexed max-heap over a plain array: parent (i-1)/2,
// children 2i+1 and 2i+2. The array length is the heap size.
fn heapPushMax(v: i64) {
    heap.push(v);
    var i: i64 = heap.len - 1;
    while i > 0 {
        let p: i64 = (i - 1) / 2;
        if heap[p] >= heap[i] { break; }
        let t: i64 = heap[p];
        heap[p] = heap[i];
        heap[i] = t;
        i = p;
    }
}

fn heapPopMax() -> i64 {
    var result: i64 = heap[0];
    var last: i64 = heap[heap.len - 1];
    heap.pop();
    if heap.len > 0 {
        heap[0] = last;
        var i: i64 = 0;
        while true {
            let left: i64 = 2 * i + 1;
            let right: i64 = 2 * i + 2;
            var largest: i64 = i;
            if left < heap.len && heap[left] > heap[largest] { largest = left; }
            if right < heap.len && heap[right] > heap[largest] { largest = right; }
            if largest == i { break; }
            let t: i64 = heap[i];
            heap[i] = heap[largest];
            heap[largest] = t;
            i = largest;
        }
    }
    return result;
}

// Hand-written min-heap of (dist, node) pairs in two parallel arrays,
// compared by dist first and then by node id. The popped pair is
// left in g_pop_d / g_pop_u.
fn pqLess(a: i64, b: i64) -> bool {
    if pqD[a] != pqD[b] { return pqD[a] < pqD[b]; }
    return pqN[a] < pqN[b];
}

fn pqPushMin(d: i64, u: i64) {
    pqD.push(d);
    pqN.push(u);
    var i: i64 = pqD.len - 1;
    while i > 0 {
        let p: i64 = (i - 1) / 2;
        if !pqLess(i, p) { break; }
        let td: i64 = pqD[p];
        pqD[p] = pqD[i];
        pqD[i] = td;
        let tn: i64 = pqN[p];
        pqN[p] = pqN[i];
        pqN[i] = tn;
        i = p;
    }
}

fn pqPopMin() {
    g_pop_d = pqD[0];
    g_pop_u = pqN[0];
    let lastD: i64 = pqD[pqD.len - 1];
    let lastN: i64 = pqN[pqN.len - 1];
    pqD.pop();
    pqN.pop();
    if pqD.len > 0 {
        pqD[0] = lastD;
        pqN[0] = lastN;
        var i: i64 = 0;
        while true {
            let left: i64 = 2 * i + 1;
            let right: i64 = 2 * i + 2;
            var smallest: i64 = i;
            if left < pqD.len && pqLess(left, smallest) { smallest = left; }
            if right < pqD.len && pqLess(right, smallest) { smallest = right; }
            if smallest == i { break; }
            let td: i64 = pqD[i];
            pqD[i] = pqD[smallest];
            pqD[smallest] = td;
            let tn: i64 = pqN[i];
            pqN[i] = pqN[smallest];
            pqN[smallest] = tn;
            i = smallest;
        }
    }
}

fn main() {
    // Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
    // over the xorshift64 stream seeded with 777.
    var arr: i64[>..] = [];
    for i in SORTED_N {
        arr.push(i * 2);
    }

    var total: i64 = 0;
    var state: u64 = 777;
    for s in SEARCHES {
        state = xs_next(state);
        let target: i64 = (state % 1000000) as i64;
        var lo: i64 = 0;
        var hi: i64 = SORTED_N - 1;
        var found: i64 = -1;
        while lo <= hi {
            let mid: i64 = (lo + hi) / 2;
            if arr[mid] == target {
                found = mid;
                break;
            } else if arr[mid] < target {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        total = (total * 31 + (found + 1)) % MOD;
    }

    // Phase 2: continue the same stream; push 200000 values into the
    // hand max-heap, then pop them all in descending order.
    for h in HEAP_N {
        state = xs_next(state);
        heapPushMax((state % 1000000) as i64);
    }
    for h in HEAP_N {
        let v: i64 = heapPopMax();
        total = (total * 31 + (v % MOD)) % MOD;
    }

    // Phase 3: directed graph built from a fresh stream seeded with
    // 4242, then Dijkstra from node 0 driven by the hand min-heap.
    // Edges are appended in the same order in every entry; duplicate
    // targets and their weights are kept. Each node has at most the
    // four listed targets, hence the [..4] adjacency lists.
    for i in VERTICES {
        pool.push(Node { adjTo: [], adjW: [] });
    }
    var gs: u64 = 4242;
    for i in VERTICES {
        let idx: i64 = i;
        let j0: i64 = (idx + 1) % VERTICES;
        if j0 != idx {
            gs = xs_next(gs);
            let w0: i64 = 1 + ((gs % 97) as i64);
            pool[idx].adjTo.push(j0);
            pool[idx].adjW.push(w0);
        }
        let j1: i64 = (idx * 7 + 3) % VERTICES;
        if j1 != idx {
            gs = xs_next(gs);
            let w1: i64 = 1 + ((gs % 97) as i64);
            pool[idx].adjTo.push(j1);
            pool[idx].adjW.push(w1);
        }
        let j2: i64 = (idx * 13 + 29) % VERTICES;
        if j2 != idx {
            gs = xs_next(gs);
            let w2: i64 = 1 + ((gs % 97) as i64);
            pool[idx].adjTo.push(j2);
            pool[idx].adjW.push(w2);
        }
        let j3: i64 = (idx * 31 + 101) % VERTICES;
        if j3 != idx {
            gs = xs_next(gs);
            let w3: i64 = 1 + ((gs % 97) as i64);
            pool[idx].adjTo.push(j3);
            pool[idx].adjW.push(w3);
        }
    }

    var dist: i64[>..] = [];
    for i in VERTICES {
        dist.push(INF);
    }
    dist[0] = 0;
    var visited: bool[>..] = [];
    for i in VERTICES {
        visited.push(false);
    }

    pqPushMin(0, 0);
    while pqD.len > 0 {
        pqPopMin();
        let d: i64 = g_pop_d;
        let u: i64 = g_pop_u;
        if d <= dist[u] && !visited[u] {
            visited[u] = true;
            total = (total * 31 + (d % MOD)) % MOD;
            for k in pool[u].adjTo.len {
                let v: i64 = pool[u].adjTo[k];
                let w: i64 = pool[u].adjW[k];
                let nd: i64 = d + w;
                if nd < dist[v] {
                    dist[v] = nd;
                    pqPushMin(nd, v);
                }
            }
        }
    }

    print(VERTICES);
    print(total);
}
