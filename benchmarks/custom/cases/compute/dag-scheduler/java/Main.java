// dag-scheduler (java entry) -- Kahn wavefront scheduling over a DAG.
//
// TASKS tasks indexed 0..TASKS-1. Task i depends on the deduplicated set
// {i-1, i/2, (31*i+17)%i} (i=0: none). The scheduler repeatedly takes the
// ready wave (unresolved-dependency count 0, not yet run), executes the
// wave concurrently (one virtual-thread task per wave member, joined via
// Future.get), then decrements each finished task's dependents' counts.
// Task i computes val[i] = (i+1) + sum(val[dep]) modulo MOD. After all
// waves, fold BY INDEX: total = sum(val[i]) % MOD and xor_fold = XOR of
// val[i].
//
// Identical constants, generation, waves, formula and output (two lines:
// total, then xor_fold) in every language entry; see ../README.md.
// Java 21 virtual threads are the lightweight task surface, matching the
// async-fanout entry's mechanism.

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    private static final int TASKS = 250000;
    private static final int MOD = 1000000007;

    private static int[] depsOf(int i) {
        if (i == 0) {
            return new int[0];
        }
        int[] candidates = {i - 1, i / 2, (31 * i + 17) % i};
        int[] out = new int[3];
        int n = 0;
        for (int d : candidates) {
            boolean seen = false;
            for (int k = 0; k < n; k++) {
                if (out[k] == d) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                out[n++] = d;
            }
        }
        return Arrays.copyOf(out, n);
    }

    @SuppressWarnings("unchecked")
    public static void main(String[] args) throws Exception {
        int[][] deps = new int[TASKS][];
        List<Integer>[] dependents = new ArrayList[TASKS];
        int[] remaining = new int[TASKS];
        for (int i = 0; i < TASKS; i++) {
            deps[i] = depsOf(i);
            dependents[i] = new ArrayList<>(3);
            remaining[i] = deps[i].length;
            for (int d : deps[i]) {
                dependents[d].add(i);
            }
        }

        int[] val = new int[TASKS];

        List<Integer> ready = new ArrayList<>(1);
        for (int i = 0; i < TASKS; i++) {
            if (remaining[i] == 0) {
                ready.add(i);
            }
        }

        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        try {
            while (!ready.isEmpty()) {
                List<Integer> wave = ready;
                // Submit every wave task before joining any of them; the
                // Future.get loop is the wave barrier. Wave tasks only read
                // val[dep] for deps in earlier waves (already joined, and
                // Future.get gives the happens-before edge) and write their
                // own val[i], so there is no data race.
                List<Future<?>> futures = new ArrayList<>(wave.size());
                for (int idx : wave) {
                    futures.add(executor.submit(() -> {
                        long total = (long) idx + 1;
                        for (int d : deps[idx]) {
                            total += val[d];
                        }
                        val[idx] = (int) (total % MOD);
                        return null;
                    }));
                }
                for (Future<?> future : futures) {
                    future.get();
                }

                List<Integer> nxt = new ArrayList<>(wave.size());
                for (int u : wave) {
                    for (int w : dependents[u]) {
                        remaining[w]--;
                        if (remaining[w] == 0) {
                            nxt.add(w);
                        }
                    }
                }
                ready = nxt;
            }
        } finally {
            executor.shutdown();
        }

        long total = 0;
        int xorFold = 0;
        for (int i = 0; i < TASKS; i++) {
            total = (total + val[i]) % MOD;
            xorFold ^= val[i];
        }
        System.out.println(total);
        System.out.println(xorFold);
    }
}
