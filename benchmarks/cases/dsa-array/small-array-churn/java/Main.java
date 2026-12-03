public class Main {
    static long[] makeTriple(long value) {
        return new long[] {value, value + 1, value + 2};
    }

    public static void main(String[] args) {
        long total = 0;
        for (long i = 0; i < 3_000_000; i++) {
            long[] values = makeTriple(i);
            total += values[0] + values[1] + values[2];
        }
        System.out.println(total);
    }
}
