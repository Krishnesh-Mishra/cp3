import java.util.HashMap;

class Main {
    public static void main(String[] args) {
        long total = 0;
        for (long i = 0; i < 160_000; i++) {
            var map = new HashMap<Long, Long>();
            for (long key = 0; key < i % 5; key++) {
                map.put(key, i * 17 + key);
            }
            long size = map.size();
            total += size + map.getOrDefault(size - 1, 0L);
        }
        System.out.println(total);
    }
}
