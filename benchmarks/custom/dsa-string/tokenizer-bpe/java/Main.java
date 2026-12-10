public class Main {
    static final int TEXT_BYTES = 300000;
    static final int MERGES = 64;
    static final int MOD = 1000003;

    static final String[] WORDS = {
        "time", "year", "work", "home", "over", "under", "river", "stone",
        "forest", "mountain", "garden", "silver", "golden", "winter",
        "summer", "spring", "autumn", "morning", "evening", "window",
        "village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
        "thunder", "lightning", "rainbow", "sunshine", "moonlight",
        "starlight", "firefly", "butterfly", "dragonfly", "ladybug",
        "grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
        "unicorn", "griffin", "wizard", "knight", "warrior", "healer",
        "archer", "rogue", "bard", "monk", "priest", "temple", "castle",
        "tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
        "island", "lagoon",
    };

    // 32-bit LCG held in a long masked to 32 bits (same arithmetic as the
    // explicitly masked Python/JS entries).
    static long lcgNext(long state) {
        return (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
    }

    public static void main(String[] args) {
        // Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until
        // the byte length reaches TEXT_BYTES (final word may overshoot).
        long state = 4242;
        int[] text = new int[TEXT_BYTES + 16];
        int textLen = 0;
        while (textLen < TEXT_BYTES) {
            state = lcgNext(state);
            String word = WORDS[(int) (state % 64)];
            for (int j = 0; j < word.length(); ++j) {
                text[textLen++] = word.charAt(j);
            }
            text[textLen++] = 32;
        }

        // Fixed merge table: LCG32 seed 777 picks a word, then a position
        // inside it; the pair is the two bytes at that position. Rank r
        // creates token id 256 + r. (See README for why this differs from
        // the naive next() % (256 + r) draw.)
        state = 777;
        int[] pairA = new int[MERGES];
        int[] pairB = new int[MERGES];
        for (int r = 0; r < MERGES; ++r) {
            state = lcgNext(state);
            String word = WORDS[(int) (state % 64)];
            state = lcgNext(state);
            int pos = (int) (state % (word.length() - 1));
            pairA[r] = word.charAt(pos);
            pairB[r] = word.charAt(pos + 1);
        }

        // Encode: token ids start as the text bytes; one left-to-right
        // pass per rank merges every non-overlapping occurrence.
        int[] toks = text;
        int toksLen = textLen;
        long mergedTotal = 0;
        for (int r = 0; r < MERGES; ++r) {
            int a = pairA[r];
            int b = pairB[r];
            int newId = 256 + r;
            int[] out = new int[toksLen];
            int outLen = 0;
            int i = 0;
            while (i < toksLen) {
                if (i + 1 < toksLen && toks[i] == a && toks[i + 1] == b) {
                    out[outLen++] = newId;
                    i += 2;
                    ++mergedTotal;
                } else {
                    out[outLen++] = toks[i];
                    ++i;
                }
            }
            toks = out;
            toksLen = outLen;
        }

        // Fold the encoded ids.
        int h = 0;
        for (int i = 0; i < toksLen; ++i) {
            h = (h * 31 + toks[i]) % MOD;
        }

        // Decode by iterative expansion over an explicit stack, then fold
        // both byte sequences and compare them (and the bytes themselves).
        int[] decoded = new int[textLen];
        int decodedLen = 0;
        int[] stack = new int[2 * toksLen + 64];
        int sp = 0;
        for (int t = 0; t < toksLen; ++t) {
            stack[sp++] = toks[t];
            while (sp > 0) {
                int x = stack[--sp];
                if (x < 256) {
                    decoded[decodedLen++] = x;
                } else {
                    // Push pairB first so pairA is popped (expanded)
                    // before it.
                    stack[sp++] = pairB[x - 256];
                    stack[sp++] = pairA[x - 256];
                }
            }
        }

        int decodedMatch = 1;
        int hText = 0;
        int hDecoded = 0;
        if (decodedLen != textLen) {
            decodedMatch = 0;
        } else {
            for (int i = 0; i < textLen; ++i) {
                hText = (hText * 31 + text[i]) % MOD;
                hDecoded = (hDecoded * 31 + decoded[i]) % MOD;
                if (text[i] != decoded[i]) decodedMatch = 0;
            }
            if (hText != hDecoded) decodedMatch = 0;
        }

        System.out.println(toksLen);
        System.out.println(h);
        System.out.println(mergedTotal);
        System.out.println(decodedMatch);
    }
}
