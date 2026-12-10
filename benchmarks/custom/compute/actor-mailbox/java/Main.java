// actor-mailbox (java entry) -- hand-rolled per-actor queues, simulated
// sequentially in one thread (no stdlib actor primitive is used).
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5, masked to
// 32 bits each step on a long state) and enqueues value
// (msg * 31 + 7) % 10007 on that actor if its queue length (list size
// minus head index) is below CAP, else counts an overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum. Plain loop: no yield is inserted between passes.
//
// Same workload and same output as every other language entry (see
// the task README).

import java.util.ArrayList;

public class Main {
    private static final long ACTORS = 2000;
    private static final long CAP = 128;
    private static final long MSGS = 3000000;
    private static final long DRAIN_PER_PASS = 64;
    private static final long MASK = 4294967295L;

    @SuppressWarnings("unchecked")
    public static void main(String[] args) {
        ArrayList<Long>[] queues = new ArrayList[(int) ACTORS];
        for (int i = 0; i < ACTORS; ++i) {
            queues[i] = new ArrayList<>();
        }
        long[] heads = new long[(int) ACTORS];

        long state = 2654435769L;
        long overflow = 0;
        for (long msg = 0; msg < MSGS; ++msg) {
            state ^= (state << 13) & MASK;
            state ^= state >>> 17;
            state ^= (state << 5) & MASK;
            state &= MASK;
            int target = (int) (state % ACTORS);
            long value = (msg * 31 + 7) % 10007;
            if (queues[target].size() - heads[target] < CAP) {
                queues[target].add(value);
            } else {
                overflow = overflow + 1;
            }
        }

        long drained = 0;
        long sum = 0;
        while (true) {
            long drainedThisPass = 0;
            for (int actor = 0; actor < ACTORS; ++actor) {
                long taken = 0;
                while (taken < DRAIN_PER_PASS && heads[actor] < queues[actor].size()) {
                    sum = sum + queues[actor].get((int) heads[actor]);
                    heads[actor] = heads[actor] + 1;
                    drained = drained + 1;
                    drainedThisPass = drainedThisPass + 1;
                    taken = taken + 1;
                }
            }
            if (drainedThisPass == 0) break;
        }

        System.out.println(drained);
        System.out.println(sum);
        System.out.println(overflow);
    }
}
