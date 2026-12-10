// actor-mailbox (rust entry) -- hand-rolled per-actor queues, simulated
// sequentially in one thread (no stdlib actor primitive is used).
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5, u32 wrap)
// and enqueues value (msg * 31 + 7) % 10007 on that actor if its
// queue length (Vec len minus head index) is below CAP, else counts
// an overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum. Rust std has no async runtime here, so this is a plain loop.
//
// Same workload and same output as every other language entry (see
// the task README).

const ACTORS: i64 = 2000;
const CAP: i64 = 128;
const MSGS: i64 = 3000000;
const DRAIN_PER_PASS: i64 = 64;

fn main() {
    let mut queues: Vec<Vec<i64>> = vec![Vec::new(); ACTORS as usize];
    let mut heads: Vec<i64> = vec![0; ACTORS as usize];

    let mut state: u32 = 2654435769;
    let mut overflow: i64 = 0;
    for msg in 0..MSGS {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        let target = (state % ACTORS as u32) as usize;
        let value = (msg * 31 + 7) % 10007;
        if queues[target].len() as i64 - heads[target] < CAP {
            queues[target].push(value);
        } else {
            overflow += 1;
        }
    }

    let mut drained: i64 = 0;
    let mut sum: i64 = 0;
    loop {
        let mut drained_this_pass: i64 = 0;
        for actor in 0..ACTORS as usize {
            let mut taken: i64 = 0;
            while taken < DRAIN_PER_PASS
                && heads[actor] < queues[actor].len() as i64
            {
                sum += queues[actor][heads[actor] as usize];
                heads[actor] += 1;
                drained += 1;
                drained_this_pass += 1;
                taken += 1;
            }
        }
        if drained_this_pass == 0 {
            break;
        }
    }

    println!("{drained}\n{sum}\n{overflow}");
}
