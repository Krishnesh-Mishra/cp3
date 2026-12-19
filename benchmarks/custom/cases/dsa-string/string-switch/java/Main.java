public class Main {
  static int classify(String key) {
    switch (key) {
      case "a": return 1;
      case "aa": return 2;
      case "aaa": return 3;
      case "aaaa": return 4;
      case "aaaaa": return 5;
      case "aaaaaa": return 6;
      case "aaaaaaa": return 7;
      case "aaaaaaaa": return 8;
      case "aaaaaaaaa": return 9;
      case "aaaaaaaaaa": return 10;
      case "aaaaaaaaaaa": return 11;
      case "aaaaaaaaaaaa": return 12;
      case "aaaaaaaaaaaaa": return 13;
      case "aaaaaaaaaaaaaa": return 14;
      case "aaaaaaaaaaaaaaa": return 15;
      case "aaaaaaaaaaaaaaaa": return 16;
      default: return 17;
    }
  }

  public static void main(String[] args) {
    String[] keys = {"a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss"};
    long checksum = 0;
    for (int i = 0; i < 2_000_000; ++i) {
      checksum += classify(keys[i % keys.length]);
    }
    System.out.println(checksum);
  }
}
