// prompt-context-builder (java entry) -- simulated chat prompt context:
// an 8192-character system string, a sliding window of at most 400 messages
// (oldest evicted with ArrayList.remove(0)), and every 25 steps a
// hand-written serialization of the whole context built from a parts list
// plus String.join. The escape rule is backslash -> "\\" first, then
// quote -> "\"; no JSON library is used for serialization. Same workload
// and output as every other entry (see the case README).
//
// Build:  javac -d . Main.java
// Run:    java Main

import java.util.ArrayList;

public class Main {
    static final int SYSTEM_LEN = 8192;
    static final int WINDOW = 400;
    static final int STEPS = 30000;
    static final long MOD = 1000000007L;

    static String escapeText(String s) {
        return s.replace("\\", "\\\\").replace("\"", "\\\"");
    }

    static String buildSystem() {
        StringBuilder system = new StringBuilder(SYSTEM_LEN);
        for (int i = 0; i < SYSTEM_LEN; i++) {
            system.append((char) (32 + ((i * 31) % 95)));
        }
        return system.toString();
    }

    public static void main(String[] args) {
        String system = buildSystem();
        ArrayList<String> window = new ArrayList<>();
        long total = 0;
        for (int s = 0; s < STEPS; s++) {
            int start = (s * 7919) % (SYSTEM_LEN - 512);
            int toolLen = 128 + (s % 128);
            StringBuilder tool = new StringBuilder(toolLen);
            for (int j = 0; j < toolLen; j++) {
                tool.append((char) (32 + (((s * 131 + j * 17) % 95))));
            }
            String message = system.substring(start, start + 512) + "|" + tool;
            window.add(message);
            if (window.size() > WINDOW) {
                window.remove(0);
            }
            if (s % 25 == 24) {
                ArrayList<String> parts = new ArrayList<>();
                parts.add("{\"system\":\"");
                parts.add(escapeText(system));
                parts.add("\",\"messages\":[");
                for (int idx = 0; idx < window.size(); idx++) {
                    if (idx > 0) {
                        parts.add(",");
                    }
                    parts.add("\"");
                    parts.add(escapeText(window.get(idx)));
                    parts.add("\"");
                }
                parts.add("]}");
                String text = String.join("", parts);
                total = (total + (long) text.length() * 31 + text.charAt(0) +
                        text.charAt(text.length() - 1)) % MOD;
            }
        }
        System.out.println(total);
    }
}
