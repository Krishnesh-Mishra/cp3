import java.util.HashSet;

public class Main {
    public static void main(String[] args) {
        final int limit = 200_000;
        HashSet<Long> items = new HashSet<>((limit * 4 + 2) / 3);
        for (long key = 0; key < limit; key++) items.add(key);
        long checksum = 0;
        for (long key = 0; key < limit; key++) {
            if (items.contains(key)) checksum += key;
        }
        System.out.println(items.size());
        System.out.println(checksum);
    }
}
