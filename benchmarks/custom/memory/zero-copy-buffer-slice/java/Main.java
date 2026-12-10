// zero-copy-buffer-slice (java entry) -- 5,000,000 ByteBuffer.slice views of
// length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Build:  javac -d <out> Main.java
// Run:    java -cp <out> Main
//
// The view mechanism is ByteBuffer.slice(index, length): the child buffer
// shares the parent's backing array at an offset (zero-copy view). The
// contrast case (dsa-array/buffer-copy) copies into a fresh byte[] per
// iteration; this case creates only views and reads three bytes.

import java.nio.ByteBuffer;

public class Main {
    private static final int BIG = 8388608; // 8 MiB
    private static final int VIEWS = 5000000;
    private static final int VIEW_LEN = 128;
    private static final long MOD = 1000000007L;

    public static void main(String[] args) {
        byte[] buf = new byte[BIG];
        for (int i = 0; i < BIG; i++) {
            buf[i] = (byte) (32 + ((i * 31) % 95));
        }
        ByteBuffer parent = ByteBuffer.wrap(buf);

        long state = 123456789L;
        long total = 0;
        for (int v = 0; v < VIEWS; v++) {
            state = (state * 1664525L + 1013904223L) % 4294967296L;
            int offset = (int) (state % (BIG - VIEW_LEN + 1));
            ByteBuffer view = parent.slice(offset, VIEW_LEN);
            int n = view.remaining();
            total = (total + view.get(0) + view.get(n / 2) + view.get(n - 1)) % MOD;
        }

        System.out.println(VIEWS);
        System.out.println(total);
    }
}
