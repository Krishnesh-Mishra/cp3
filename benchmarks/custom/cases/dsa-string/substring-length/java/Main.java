public class Main {
    public static void main(String[] args) {
        String text = "abcde01234".repeat(1024);
        long checksum = 0;
        for (int i = 0; i < 1_000_000; i++) {
            int start = i % 127;
            int end = 2048 + i % 251;
            checksum += text.substring(start, end).length();
            checksum += text.substring(start, end).length();
        }
        System.out.println(checksum);
    }
}
