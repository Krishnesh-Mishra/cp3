const SORTED_N = 500000;
const SEARCHES = 200000;
const HEAP_N = 200000;
const VERTICES = 20000;
const MOD = 65521;
const INF = 1000000000;
const MASK = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

// Hand-written 0-indexed max-heap over a plain array: parent (i-1)/2,
// children 2i+1 and 2i+2. The array length is the heap size.
function heapPushMax(heap, v) {
    heap.push(v);
    let i = heap.length - 1;
    while (i > 0) {
        const p = (i - 1) / 2 | 0;
        if (heap[p] >= heap[i]) break;
        const t = heap[p];
        heap[p] = heap[i];
        heap[i] = t;
        i = p;
    }
}

function heapPopMax(heap) {
    const result = heap[0];
    const last = heap[heap.length - 1];
    heap.pop();
    if (heap.length > 0) {
        heap[0] = last;
        let i = 0;
        while (true) {
            const left = 2 * i + 1;
            const right = 2 * i + 2;
            let largest = i;
            if (left < heap.length && heap[left] > heap[largest]) largest = left;
            if (right < heap.length && heap[right] > heap[largest]) largest = right;
            if (largest === i) break;
            const t = heap[i];
            heap[i] = heap[largest];
            heap[largest] = t;
            i = largest;
        }
    }
    return result;
}

// Hand-written min-heap of (dist, node) pairs in two parallel arrays,
// compared by dist first and then by node id.
function pqLess(hd, hn, a, b) {
    if (hd[a] !== hd[b]) return hd[a] < hd[b];
    return hn[a] < hn[b];
}

function pqPushMin(hd, hn, d, u) {
    hd.push(d);
    hn.push(u);
    let i = hd.length - 1;
    while (i > 0) {
        const p = (i - 1) / 2 | 0;
        if (!pqLess(hd, hn, i, p)) break;
        const td = hd[p];
        hd[p] = hd[i];
        hd[i] = td;
        const tn = hn[p];
        hn[p] = hn[i];
        hn[i] = tn;
        i = p;
    }
}

function pqPopMin(hd, hn) {
    const result = [hd[0], hn[0]];
    const lastD = hd[hd.length - 1];
    const lastN = hn[hn.length - 1];
    hd.pop();
    hn.pop();
    if (hd.length > 0) {
        hd[0] = lastD;
        hn[0] = lastN;
        let i = 0;
        while (true) {
            const left = 2 * i + 1;
            const right = 2 * i + 2;
            let smallest = i;
            if (left < hd.length && pqLess(hd, hn, left, smallest)) smallest = left;
            if (right < hd.length && pqLess(hd, hn, right, smallest)) smallest = right;
            if (smallest === i) break;
            const td = hd[i];
            hd[i] = hd[smallest];
            hd[smallest] = td;
            const tn = hn[i];
            hn[i] = hn[smallest];
            hn[smallest] = tn;
            i = smallest;
        }
    }
    return result;
}

// Phase 1: even keys 0, 2, ..., 999998, then hand binary searches over
// the xorshift64 stream seeded with 777.
const arr = new Int32Array(SORTED_N);
for (let i = 0; i < SORTED_N; ++i) {
    arr[i] = i * 2;
}
let total = 0;
let state = 777n;
for (let s = 0; s < SEARCHES; ++s) {
    state = xs_next(state);
    const target = Number(state % 1000000n);
    let lo = 0;
    let hi = SORTED_N - 1;
    let found = -1;
    while (lo <= hi) {
        const mid = (lo + hi) / 2 | 0;
        const mv = arr[mid];
        if (mv === target) {
            found = mid;
            break;
        } else if (mv < target) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    total = (total * 31 + (found + 1)) % MOD;
}

// Phase 2: continue the same stream; push 200000 values into the hand
// max-heap, then pop them all in descending order.
const heap = [];
for (let h = 0; h < HEAP_N; ++h) {
    state = xs_next(state);
    heapPushMax(heap, Number(state % 1000000n));
}
for (let h = 0; h < HEAP_N; ++h) {
    const v = heapPopMax(heap);
    total = (total * 31 + (v % MOD)) % MOD;
}

// Phase 3: directed graph built from a fresh stream seeded with 4242,
// then Dijkstra from node 0 driven by the hand min-heap.
const adjTo = Array.from({ length: VERTICES }, () => []);
const adjW = Array.from({ length: VERTICES }, () => []);
let gs = 4242n;
for (let i = 0; i < VERTICES; ++i) {
    const targets = [(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                     (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES];
    for (let t = 0; t < 4; ++t) {
        const j = targets[t];
        if (j !== i) {
            gs = xs_next(gs);
            const w = 1 + Number(gs % 97n);
            adjTo[i].push(j);
            adjW[i].push(w);
        }
    }
}

const dist = new Int32Array(VERTICES);
for (let i = 0; i < VERTICES; ++i) {
    dist[i] = INF;
}
dist[0] = 0;
const visited = new Uint8Array(VERTICES);

const pqD = [];
const pqN = [];
pqPushMin(pqD, pqN, 0, 0);
while (pqD.length > 0) {
    const [d, u] = pqPopMin(pqD, pqN);
    if (d > dist[u] || visited[u]) continue;
    visited[u] = 1;
    total = (total * 31 + (d % MOD)) % MOD;
    const tos = adjTo[u];
    const ws = adjW[u];
    for (let k = 0; k < tos.length; ++k) {
        const v = tos[k];
        const nd = d + ws[k];
        if (nd < dist[v]) {
            dist[v] = nd;
            pqPushMin(pqD, pqN, nd, v);
        }
    }
}

console.log(VERTICES);
console.log(total);
