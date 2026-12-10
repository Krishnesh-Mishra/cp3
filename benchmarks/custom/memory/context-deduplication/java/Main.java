// context-deduplication (java entry) -- 4,000 conversations all assigning
// the one 64 KiB PROMPT string; every 100th is mutated to
// PROMPT+"|suffix-"+id; rolling hash over every 50th conversation's full
// prompt. Output: mutated count, then hash. See ../README.md.
//
// Build:  javac -d out Main.java
// Run:    java -cp out Main
//
// A Java String reference assignment shares the immutable String (and its
// underlying byte[]); only the mutation concatenation creates a new String
// for that one conversation.

public class Main {
    static final int PROMPT_LEN = 65536;
    static final int CONVS = 4000;
    static final int MOD = 1000003;

    static class Conversation {
        long id;
        String prompt;

        Conversation(long id, String prompt) {
            this.id = id;
            this.prompt = prompt;
        }
    }

    public static void main(String[] args) {
        StringBuilder sb = new StringBuilder(PROMPT_LEN);
        for (int i = 0; i < PROMPT_LEN; ++i) {
            sb.append((char) (32 + ((i * 31) % 95)));
        }
        String prompt = sb.toString();

        Conversation[] convs = new Conversation[CONVS];
        for (long i = 0; i < CONVS; ++i) {
            convs[(int) i] = new Conversation(i, prompt);
        }

        long mutated = 0;
        for (long i = 0; i < CONVS; i += 100) {
            Conversation conv = convs[(int) i];
            conv.prompt = prompt + "|suffix-" + conv.id;
            mutated++;
        }

        long h = 0;
        for (int idx = 0; idx < CONVS; idx += 50) {
            String s = convs[idx].prompt;
            for (int j = 0; j < s.length(); ++j) {
                h = (h * 31 + s.charAt(j)) % MOD;
            }
        }

        System.out.println(mutated);
        System.out.println(h);
    }
}
