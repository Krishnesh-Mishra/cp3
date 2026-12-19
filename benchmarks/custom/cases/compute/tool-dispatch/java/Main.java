// tool-dispatch (java entry) -- 1,000 named tools in a string-keyed map,
// 600,000 LCG-driven calls, hand-built serialization and byte fold.
//
// Same workload and output in every language entry (README has the
// table/formulas/LCG/expected values). Map: HashMap<String, Tool> where
// Tool is a functional interface; factory makeTool(i) returns a lambda
// capturing kind/p/q (effectively final locals per call).

import java.util.HashMap;
import java.util.Map;

public class Main {
    private static final long MOD = 1000003L;

    private interface Tool {
        long apply(long x);
    }

    private static Tool makeTool(long i) {
        long kind = i % 8;
        long p = i % 97;
        long q = i % 53;
        return (x) -> {
            long r;
            if (kind == 0) r = x + p;
            else if (kind == 1) r = x * p + q;
            else if (kind == 2) r = x + q * 31;
            else if (kind == 3) r = x * x + p;
            else if (kind == 4) r = x * 3 + q;
            else if (kind == 5) r = x - p + MOD;
            else if (kind == 6) r = x + q * q;
            else r = (x + p) * (q + 1);
            return r % MOD;
        };
    }

    public static void main(String[] args) {
        Map<String, Tool> tools = new HashMap<>();
        for (long i = 0; i < 1000; i++) {
            tools.put("tool_" + i, makeTool(i));
        }

        long state = 123456789L;
        long success = 0;
        long fail = 0;
        long h = 0;
        for (long call = 0; call < 600000; call++) {
            state = (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
            long idx = state % 1000;
            state = (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
            long arg = state % 100000;
            state = (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
            long valid = state % 100;
            String name;
            if (valid < 5) {
                state = (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
                long bad = 1000 + (state % 500);
                name = "tool_" + bad;
                tools.get(name);
                fail++;
                continue;
            }
            name = "tool_" + idx;
            Tool tool = tools.get(name);
            long r = tool.apply(arg);
            String s = "{\"t\":\"" + name + "\",\"r\":" + r + "}";
            for (int j = 0; j < s.length(); j++) {
                h = (h * 31 + s.charAt(j)) % MOD;
            }
            success++;
        }

        System.out.println(success);
        System.out.println(fail);
        System.out.println(h);
    }
}
