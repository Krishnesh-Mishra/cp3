public class Main {
    static final int N = 200_000;
    static final int OPS = 300_000;
    static final int MOD = 65521;

    static class Elem {
        long id;
        Elem parent;
        long rank;

        Elem(long id) {
            this.id = id;
        }
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static Elem find(Elem x0) {
        Elem x = x0;
        while (x.parent != x) {
            x.parent = x.parent.parent;
            x = x.parent;
        }
        return x;
    }

    static void unite(Elem a, Elem b) {
        Elem ra = find(a);
        Elem rb = find(b);
        if (ra == rb) {
            return;
        }
        if (ra.rank < rb.rank) {
            Elem t = ra;
            ra = rb;
            rb = t;
        }
        rb.parent = ra;
        if (ra.rank == rb.rank) {
            ra.rank += 1;
        }
    }

    public static void main(String[] args) {
        Elem[] elems = new Elem[N];
        for (int i = 0; i < N; ++i) {
            Elem node = new Elem(i);
            node.parent = node;
            elems[i] = node;
        }

        long r = 12345;
        for (int op = 0; op < OPS; ++op) {
            r = xsNext(r);
            long a = Long.remainderUnsigned(r, N);
            r = xsNext(r);
            long b = Long.remainderUnsigned(r, N);
            unite(elems[(int) a], elems[(int) b]);
        }

        boolean[] seen = new boolean[N];
        long components = 0;
        long total = 0;
        for (int i = 0; i < N; ++i) {
            Elem root = find(elems[i]);
            total = (total * 31 + (root.id + 1)) % MOD;
            if (!seen[(int) root.id]) {
                seen[(int) root.id] = true;
                components += 1;
            }
        }
        System.out.println(components);
        System.out.println(total);
    }
}
