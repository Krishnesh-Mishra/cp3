import java.util.ArrayList;

public class Main {
    static final int SORTED_N = 500_000;
    static final int SEARCHES = 200_000;
    static final int HEAP_N = 200_000;
    static final int VERTICES = 20_000;
    static final long MOD = 65521;
    static final long INF = 1_000_000_000L;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    // Hand-written 0-indexed max-heap over a plain list: parent (i-1)/2,
    // children 2i+1 and 2i+2. The list size is the heap size.
    static void heapPushMax(ArrayList<Long> heap, long v) {
        heap.add(v);
        int i = heap.size() - 1;
        while (i > 0) {
            int p = (i - 1) / 2;
            if (heap.get(p) >= heap.get(i)) break;
            long t = heap.get(p);
            heap.set(p, heap.get(i));
            heap.set(i, t);
            i = p;
        }
    }

    static long heapPopMax(ArrayList<Long> heap) {
        long result = heap.get(0);
        long last = heap.get(heap.size() - 1);
        heap.remove(heap.size() - 1);
        if (!heap.isEmpty()) {
            heap.set(0, last);
            int i = 0;
            while (true) {
                int left = 2 * i + 1;
                int right = 2 * i + 2;
                int largest = i;
                if (left < heap.size() && heap.get(left) > heap.get(largest)) largest = left;
                if (right < heap.size() && heap.get(right) > heap.get(largest)) largest = right;
                if (largest == i) break;
                long t = heap.get(i);
                heap.set(i, heap.get(largest));
                heap.set(largest, t);
                i = largest;
            }
        }
        return result;
    }

    static class MinEntry {
        long dist;
        long node;

        MinEntry(long dist, long node) {
            this.dist = dist;
            this.node = node;
        }
    }

    // Hand-written min-heap of (dist, node) pairs in two parallel lists,
    // compared by dist first and then by node id.
    static boolean pqLess(ArrayList<Long> hd, ArrayList<Long> hn, int a, int b) {
        if (hd.get(a).longValue() != hd.get(b).longValue()) {
            return hd.get(a) < hd.get(b);
        }
        return hn.get(a) < hn.get(b);
    }

    static void pqPushMin(ArrayList<Long> hd, ArrayList<Long> hn, long d, long u) {
        hd.add(d);
        hn.add(u);
        int i = hd.size() - 1;
        while (i > 0) {
            int p = (i - 1) / 2;
            if (!pqLess(hd, hn, i, p)) break;
            long td = hd.get(p);
            hd.set(p, hd.get(i));
            hd.set(i, td);
            long tn = hn.get(p);
            hn.set(p, hn.get(i));
            hn.set(i, tn);
            i = p;
        }
    }

    static MinEntry pqPopMin(ArrayList<Long> hd, ArrayList<Long> hn) {
        MinEntry result = new MinEntry(hd.get(0), hn.get(0));
        long lastD = hd.get(hd.size() - 1);
        long lastN = hn.get(hn.size() - 1);
        hd.remove(hd.size() - 1);
        hn.remove(hn.size() - 1);
        if (!hd.isEmpty()) {
            hd.set(0, lastD);
            hn.set(0, lastN);
            int i = 0;
            while (true) {
                int left = 2 * i + 1;
                int right = 2 * i + 2;
                int smallest = i;
                if (left < hd.size() && pqLess(hd, hn, left, smallest)) smallest = left;
                if (right < hd.size() && pqLess(hd, hn, right, smallest)) smallest = right;
                if (smallest == i) break;
                long td = hd.get(i);
                hd.set(i, hd.get(smallest));
                hd.set(smallest, td);
                long tn = hn.get(i);
                hn.set(i, hn.get(smallest));
                hn.set(smallest, tn);
                i = smallest;
            }
        }
        return result;
    }

    public static void main(String[] args) {
        // Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
        // over the xorshift64 stream seeded with 777. The stream is an
        // unsigned 64-bit value held in a long, hence the unsigned
        // remainder for the modulo operations.
        int[] arr = new int[SORTED_N];
        for (int i = 0; i < SORTED_N; ++i) {
            arr[i] = i * 2;
        }
        long total = 0;
        long state = 777;
        for (int s = 0; s < SEARCHES; ++s) {
            state = xsNext(state);
            long target = Long.remainderUnsigned(state, 1000000);
            long lo = 0;
            long hi = SORTED_N - 1;
            long found = -1;
            while (lo <= hi) {
                long mid = (lo + hi) / 2;
                long mv = arr[(int) mid];
                if (mv == target) {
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

        // Phase 2: continue the same stream; push 200000 values into the
        // hand max-heap, then pop them all in descending order.
        ArrayList<Long> heap = new ArrayList<>();
        for (int h = 0; h < HEAP_N; ++h) {
            state = xsNext(state);
            heapPushMax(heap, Long.remainderUnsigned(state, 1000000));
        }
        for (int h = 0; h < HEAP_N; ++h) {
            long v = heapPopMax(heap);
            total = (total * 31 + (v % MOD)) % MOD;
        }

        // Phase 3: directed graph built from a fresh stream seeded with
        // 4242, then Dijkstra from node 0 driven by the hand min-heap.
        ArrayList<ArrayList<Integer>> adjTo = new ArrayList<>(VERTICES);
        ArrayList<ArrayList<Integer>> adjW = new ArrayList<>(VERTICES);
        for (int i = 0; i < VERTICES; ++i) {
            adjTo.add(new ArrayList<>());
            adjW.add(new ArrayList<>());
        }
        long gs = 4242;
        for (int i = 0; i < VERTICES; ++i) {
            int[] targets = {(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                             (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES};
            for (int t = 0; t < 4; ++t) {
                int j = targets[t];
                if (j != i) {
                    gs = xsNext(gs);
                    long w = 1 + Long.remainderUnsigned(gs, 97);
                    adjTo.get(i).add(j);
                    adjW.get(i).add((int) w);
                }
            }
        }

        long[] dist = new long[VERTICES];
        for (int i = 0; i < VERTICES; ++i) {
            dist[i] = INF;
        }
        dist[0] = 0;
        boolean[] visited = new boolean[VERTICES];

        ArrayList<Long> pqD = new ArrayList<>();
        ArrayList<Long> pqN = new ArrayList<>();
        pqPushMin(pqD, pqN, 0, 0);
        while (!pqD.isEmpty()) {
            MinEntry e = pqPopMin(pqD, pqN);
            long d = e.dist;
            long u = e.node;
            if (d > dist[(int) u] || visited[(int) u]) continue;
            visited[(int) u] = true;
            total = (total * 31 + (d % MOD)) % MOD;
            ArrayList<Integer> tos = adjTo.get((int) u);
            ArrayList<Integer> ws = adjW.get((int) u);
            for (int k = 0; k < tos.size(); ++k) {
                long v = tos.get(k);
                long nd = d + ws.get(k);
                if (nd < dist[(int) v]) {
                    dist[(int) v] = nd;
                    pqPushMin(pqD, pqN, nd, v);
                }
            }
        }

        System.out.println(VERTICES);
        System.out.println(total);
    }
}
