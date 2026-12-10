// refcount-churn (java entry) -- ZERO allocation inside the hot loop: 1024
// preallocated objects and a 4096-slot ring of object references;
// 8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
// (overwriting drops the previous reference) -> fold read. Java references
// are traced by the GC, not reference-counted: the pass/store/drop here is
// a reference copy, which is exactly the honest contrast with the
// Rc/shared_ptr entries. One checksum at the end.
//
// Same workload and same output as the C++, Rust, Go, JavaScript and Python
// entries. The pool and ring are fully preallocated; the loop body creates
// no objects, arrays or collections in any entry.

public class Main {
    private static final int POOL = 1024;
    private static final int RING = 4096;
    private static final int ITER = 8_000_000;
    private static final long MOD = 1_000_000_007L;

    private static final class Obj {
        final long id;
        final long val;

        Obj(long id, long val) {
            this.id = id;
            this.val = val;
        }
    }

    private static Obj f1(Obj o) { return o; }
    private static Obj f2(Obj o) { return o; }
    private static Obj f3(Obj o) { return o; }

    public static void main(String[] args) {
        Obj[] pool = new Obj[POOL];
        for (int i = 0; i < POOL; i++) {
            pool[i] = new Obj(i, (i * 1103515245L + 12345L) % 1000003L);
        }
        Obj[] ring = new Obj[RING]; // all null

        long state = 123456789L;
        long total = 0;
        for (int iter = 0; iter < ITER; iter++) {
            state ^= state << 13;
            state &= 0xFFFFFFFFL;
            state ^= state >>> 17;
            state ^= state << 5;
            state &= 0xFFFFFFFFL;
            Obj obj = f3(f2(f1(pool[(int) (state % 1024)])));
            ring[iter % RING] = obj;
            total = (total + obj.val) % MOD;
            if (iter % 1024 == 0) {
                Obj temp = obj;
                temp = null;
            }
        }
        System.out.println(total);
    }
}
