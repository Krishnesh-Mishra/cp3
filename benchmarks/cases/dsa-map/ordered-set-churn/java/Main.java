import java.util.ArrayList;
import java.util.LinkedHashSet;

public class Main {
    private static String keyFor(String prefix, int index) {
        String digits = Integer.toString(index);
        return prefix + "000000".substring(digits.length()) + digits;
    }

    public static void main(String[] args) {
        final int limit = 10_000, removed = 6_000;
        String prefix = "set-key-".repeat(10);
        LinkedHashSet<String> items = new LinkedHashSet<>();
        for (int i = 0; i < limit; i++) items.add(keyFor(prefix, i));
        for (int i = 0; i < removed; i++) items.remove(keyFor(prefix, i));
        for (int i = 0; i < removed; i++) items.add(keyFor(prefix, i));
        ArrayList<String> values = new ArrayList<>(items);
        long checksum = 0;
        for (String key : values) {
            checksum = (checksum * 31 + Integer.parseInt(key, 80, key.length(), 10)) % 1_000_000_007;
        }
        System.out.println(values.size());
        System.out.println(checksum);
    }
}
