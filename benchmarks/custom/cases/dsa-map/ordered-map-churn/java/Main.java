import java.util.ArrayList;
import java.util.LinkedHashMap;

public class Main {
    private static String keyFor(String prefix, int index) {
        String digits = Integer.toString(index);
        return prefix + "000000".substring(digits.length()) + digits;
    }

    public static void main(String[] args) {
        final int limit = 150_000, removed = 100_000;
        String prefix = "map-key-".repeat(10);
        LinkedHashMap<String, Integer> items = new LinkedHashMap<>();
        for (int i = 0; i < limit; i++) items.put(keyFor(prefix, i), i);
        for (int i = 0; i < removed; i++) items.remove(keyFor(prefix, i));
        for (int i = 0; i < removed; i++) items.put(keyFor(prefix, i), i);
        ArrayList<Integer> values = new ArrayList<>(items.values());
        long checksum = 0;
        for (int value : values) checksum = (checksum * 31 + value) % 1_000_000_007;
        System.out.println(values.size());
        System.out.println(checksum);
    }
}
