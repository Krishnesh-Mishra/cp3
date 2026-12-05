public class Main {
    public static void main(String[] args) {
        String text = "abcde01234".repeat(1024);
        long checksum = 0;
        for (int i = 0; i < 500_000; i++) {
            int start = i % 127;
            int end = 2048 + i % 251;
            String part = text.substring(start, end);
            checksum += part.indexOf("01234");
            checksum += part.lastIndexOf("abcde");
        }
        System.out.println(checksum);
    }
}
