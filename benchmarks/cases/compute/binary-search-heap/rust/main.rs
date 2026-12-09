const SORTED_N: i64 = 500_000;
const SEARCHES: i64 = 200_000;
const HEAP_N: i64 = 200_000;
const VERTICES: i64 = 20_000;
const MOD: i64 = 65521;
const INF: i64 = 1_000_000_000;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

// Hand-written 0-indexed max-heap over a plain array: parent (i-1)/2,
// children 2i+1 and 2i+2. The backing Vec's length is the heap size.
fn heap_push_max(heap: &mut Vec<i64>, v: i64) {
    heap.push(v);
    let mut i: usize = heap.len() - 1;
    while i > 0 {
        let p: usize = (i - 1) / 2;
        if heap[p] >= heap[i] {
            break;
        }
        let t: i64 = heap[p];
        heap[p] = heap[i];
        heap[i] = t;
        i = p;
    }
}

fn heap_pop_max(heap: &mut Vec<i64>) -> i64 {
    let result: i64 = heap[0];
    let last: i64 = *heap.last().unwrap();
    heap.pop();
    if !heap.is_empty() {
        heap[0] = last;
        let mut i: usize = 0;
        loop {
            let left: usize = 2 * i + 1;
            let right: usize = 2 * i + 2;
            let mut largest: usize = i;
            if left < heap.len() && heap[left] > heap[largest] {
                largest = left;
            }
            if right < heap.len() && heap[right] > heap[largest] {
                largest = right;
            }
            if largest == i {
                break;
            }
            let t: i64 = heap[i];
            heap[i] = heap[largest];
            heap[largest] = t;
            i = largest;
        }
    }
    result
}

// Hand-written min-heap of (dist, node) pairs in two parallel arrays,
// compared by dist first and then by node id.
fn pq_less(hd: &[i64], hn: &[i64], a: usize, b: usize) -> bool {
    if hd[a] != hd[b] {
        return hd[a] < hd[b];
    }
    hn[a] < hn[b]
}

fn pq_push_min(hd: &mut Vec<i64>, hn: &mut Vec<i64>, d: i64, u: i64) {
    hd.push(d);
    hn.push(u);
    let mut i: usize = hd.len() - 1;
    while i > 0 {
        let p: usize = (i - 1) / 2;
        if !pq_less(hd, hn, i, p) {
            break;
        }
        let td: i64 = hd[p];
        hd[p] = hd[i];
        hd[i] = td;
        let tn: i64 = hn[p];
        hn[p] = hn[i];
        hn[i] = tn;
        i = p;
    }
}

fn pq_pop_min(hd: &mut Vec<i64>, hn: &mut Vec<i64>) -> (i64, i64) {
    let result: (i64, i64) = (hd[0], hn[0]);
    let last_d: i64 = *hd.last().unwrap();
    let last_n: i64 = *hn.last().unwrap();
    hd.pop();
    hn.pop();
    if !hd.is_empty() {
        hd[0] = last_d;
        hn[0] = last_n;
        let mut i: usize = 0;
        loop {
            let left: usize = 2 * i + 1;
            let right: usize = 2 * i + 2;
            let mut smallest: usize = i;
            if left < hd.len() && pq_less(hd, hn, left, smallest) {
                smallest = left;
            }
            if right < hd.len() && pq_less(hd, hn, right, smallest) {
                smallest = right;
            }
            if smallest == i {
                break;
            }
            let td: i64 = hd[i];
            hd[i] = hd[smallest];
            hd[smallest] = td;
            let tn: i64 = hn[i];
            hn[i] = hn[smallest];
            hn[smallest] = tn;
            i = smallest;
        }
    }
    result
}

fn main() {
    // Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
    // over the xorshift64 stream seeded with 777.
    let mut arr: Vec<i64> = Vec::with_capacity(SORTED_N as usize);
    let mut i: i64 = 0;
    while i < SORTED_N {
        arr.push(i * 2);
        i += 1;
    }
    let mut total: i64 = 0;
    let mut state: u64 = 777;
    let mut s: i64 = 0;
    while s < SEARCHES {
        state = xs_next(state);
        let target: i64 = (state % 1_000_000) as i64;
        let mut lo: i64 = 0;
        let mut hi: i64 = SORTED_N - 1;
        let mut found: i64 = -1;
        while lo <= hi {
            let mid: i64 = (lo + hi) / 2;
            let mv: i64 = arr[mid as usize];
            if mv == target {
                found = mid;
                break;
            } else if mv < target {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        total = (total * 31 + (found + 1)) % MOD;
        s += 1;
    }

    // Phase 2: continue the same stream; push 200000 values into the
    // hand max-heap, then pop them all in descending order.
    let mut heap: Vec<i64> = Vec::new();
    let mut h: i64 = 0;
    while h < HEAP_N {
        state = xs_next(state);
        heap_push_max(&mut heap, (state % 1_000_000) as i64);
        h += 1;
    }
    let mut h2: i64 = 0;
    while h2 < HEAP_N {
        let v: i64 = heap_pop_max(&mut heap);
        total = (total * 31 + (v % MOD)) % MOD;
        h2 += 1;
    }

    // Phase 3: directed graph built from a fresh stream seeded with
    // 4242, then Dijkstra from node 0 driven by the hand min-heap.
    let mut adj_to: Vec<Vec<i64>> = vec![Vec::new(); VERTICES as usize];
    let mut adj_w: Vec<Vec<i64>> = vec![Vec::new(); VERTICES as usize];
    let mut gs: u64 = 4242;
    let mut gi: i64 = 0;
    while gi < VERTICES {
        let targets: [i64; 4] = [
            (gi + 1) % VERTICES,
            (gi * 7 + 3) % VERTICES,
            (gi * 13 + 29) % VERTICES,
            (gi * 31 + 101) % VERTICES,
        ];
        let mut t: usize = 0;
        while t < targets.len() {
            let j: i64 = targets[t];
            if j != gi {
                gs = xs_next(gs);
                let w: i64 = 1 + (gs % 97) as i64;
                adj_to[gi as usize].push(j);
                adj_w[gi as usize].push(w);
            }
            t += 1;
        }
        gi += 1;
    }

    let mut dist: Vec<i64> = vec![INF; VERTICES as usize];
    dist[0] = 0;
    let mut visited: Vec<bool> = vec![false; VERTICES as usize];

    let mut pq_d: Vec<i64> = Vec::new();
    let mut pq_n: Vec<i64> = Vec::new();
    pq_push_min(&mut pq_d, &mut pq_n, 0, 0);
    while !pq_d.is_empty() {
        let (d, u) = pq_pop_min(&mut pq_d, &mut pq_n);
        if d > dist[u as usize] || visited[u as usize] {
            continue;
        }
        visited[u as usize] = true;
        total = (total * 31 + (d % MOD)) % MOD;
        let mut k: usize = 0;
        while k < adj_to[u as usize].len() {
            let v: i64 = adj_to[u as usize][k];
            let nd: i64 = d + adj_w[u as usize][k];
            if nd < dist[v as usize] {
                dist[v as usize] = nd;
                pq_push_min(&mut pq_d, &mut pq_n, nd, v);
            }
            k += 1;
        }
    }

    println!("{VERTICES}\n{total}");
}
