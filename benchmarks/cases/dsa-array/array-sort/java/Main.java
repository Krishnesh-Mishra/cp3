import java.util.Arrays;
import java.util.Locale;

public class Main {
    static int[] makeValues() {
        String[] words = "India is a Great Country".split(" ");
        int a = 0, b = 1;
        StringBuilder text = new StringBuilder();
        for (int i = 0; i < 12_000; ++i) {
            for (int j = words.length - 1; j > 0; --j) {
                int next = (a + b) % 60;
                a = b;
                b = next;
                int k = a % (j + 1);
                String word = words[j];
                words[j] = words[k];
                words[k] = word;
            }
            if (i != 0) text.append(' ');
            text.append(String.join(" ", words));
        }
        return text.toString().toLowerCase(Locale.ROOT).chars()
                .filter(character -> character != ' ')
                .map(character -> character - 'a' + 1)
                .toArray();
    }

    public static void main(String[] args) {
        int[] values = makeValues();
        if (args.length > 0 && args[0].equals("parallel")) Arrays.parallelSort(values);
        else Arrays.sort(values);
        int checksum = 0;
        for (int value : values) checksum = (checksum * 31 + value) % 65_521;
        System.out.println(values.length);
        System.out.println(checksum);
    }
}
