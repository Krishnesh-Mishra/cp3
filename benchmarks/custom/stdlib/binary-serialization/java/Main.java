// binary-serialization (java entry) -- generate 80,000 records, encode them
// two-pass into one exact-size byte[] via ByteBuffer.wrap (little-endian),
// decode sequentially verifying every field (floats by raw bits), and fold.
//
// Build: javac -d out Main.java && java -cp out Main
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

public class Main {
    private static final int RECORDS = 80000;
    private static final long MOD = 1000000007L;
    private static final long MOD_SMALL = 1000003L;

    private static final class Rec {
        int id;
        double score;
        byte[] name;
        byte[][] tags;
        boolean hasOpt;
        double opt;
    }

    private static void check(boolean cond, String msg) {
        if (!cond) {
            throw new IllegalStateException(msg);
        }
    }

    private static long foldBits(long h, long bits) {
        long lo = bits & 0xFFFFFFFFL;
        long hi = (bits >>> 32) & 0xFFFFFFFFL;
        return (h * 31 + lo % MOD_SMALL + hi % MOD_SMALL) % MOD;
    }

    public static void main(String[] args) {
        Rec[] records = new Rec[RECORDS];
        for (int i = 0; i < RECORDS; i++) {
            Rec r = new Rec();
            r.id = i;
            r.score = ((i * 37) % 100000) / 1000.0;
            r.name = ("rec-" + i).getBytes(StandardCharsets.US_ASCII);
            r.tags = new byte[i % 5][];
            for (int t = 0; t < i % 5; t++) {
                r.tags[t] = ("t" + t).getBytes(StandardCharsets.US_ASCII);
            }
            r.hasOpt = i % 3 == 0;
            r.opt = r.hasOpt ? ((i * 53) % 10000) / 1000.0 : 0.0;
            records[i] = r;
        }

        int size = 4;
        for (Rec r : records) {
            size += 1 + 4 + 8 + 2 + r.name.length;
            for (byte[] tag : r.tags) {
                size += 2 + tag.length;
            }
            if (r.hasOpt) {
                size += 8;
            }
        }

        byte[] buf = new byte[size];
        ByteBuffer out = ByteBuffer.wrap(buf).order(ByteOrder.LITTLE_ENDIAN);
        out.putInt(RECORDS);
        for (Rec r : records) {
            int flags = (r.tags.length << 1) | (r.hasOpt ? 1 : 0);
            out.put((byte) flags);
            out.putInt(r.id);
            out.putDouble(r.score);
            out.putChar((char) r.name.length);
            out.put(r.name);
            for (byte[] tag : r.tags) {
                out.putChar((char) tag.length);
                out.put(tag);
            }
            if (r.hasOpt) {
                out.putDouble(r.opt);
            }
        }
        check(out.position() == size, "encode length");

        long encodedLength = buf.length;
        long idSum = 0;
        long bitsFold = 0;
        long nameHash = 0;

        ByteBuffer in = ByteBuffer.wrap(buf).order(ByteOrder.LITTLE_ENDIAN);
        check(in.getInt() == RECORDS, "count");
        for (Rec r : records) {
            int flags = in.get() & 0xFF;
            check(flags == ((r.tags.length << 1) | (r.hasOpt ? 1 : 0)), "flags");
            int id = in.getInt();
            check(id == r.id, "id");
            idSum = (idSum + id) % MOD;
            double score = in.getDouble();
            long bits = Double.doubleToRawLongBits(score);
            check(bits == Double.doubleToRawLongBits(r.score), "score bits");
            bitsFold = foldBits(bitsFold, bits);
            int nameLen = in.getChar();
            check(nameLen == r.name.length, "name len");
            for (int k = 0; k < nameLen; k++) {
                int b = in.get() & 0xFF;
                check(b == (r.name[k] & 0xFF), "name byte");
                nameHash = (nameHash * 31 + b) % MOD_SMALL;
            }
            for (byte[] tag : r.tags) {
                int tagLen = in.getChar();
                check(tagLen == tag.length, "tag len");
                for (int k = 0; k < tagLen; k++) {
                    int b = in.get() & 0xFF;
                    check(b == (tag[k] & 0xFF), "tag byte");
                    nameHash = (nameHash * 31 + b) % MOD_SMALL;
                }
            }
            if (r.hasOpt) {
                double opt = in.getDouble();
                long obits = Double.doubleToRawLongBits(opt);
                check(obits == Double.doubleToRawLongBits(r.opt), "opt bits");
                bitsFold = foldBits(bitsFold, obits);
            }
        }
        check(in.position() == buf.length, "decode length");

        System.out.println(encodedLength);
        System.out.println(idSum);
        System.out.println(bitsFold);
        System.out.println(nameHash);
    }
}
