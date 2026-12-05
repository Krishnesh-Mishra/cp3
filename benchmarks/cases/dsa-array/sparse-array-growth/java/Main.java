public class Main {
    public static void main(String[] args) {
        final int limit = 4_000_000;
        final int period = 257;
        long[] values = new long[(limit + period - 1) / period];
        int size = 0;
        for (long i = 0; i < limit; i++) {
            if (i % period == 0) values[size++] = i;
        }
        long checksum = 0;
        for (int i = 0; i < size; i++) {
            checksum += values[i];
        }
        System.out.println(size);
        System.out.println(checksum);
    }
}
