fn main() {
    let mut scores: Vec<i32> = (0..4096).map(|i| i * 97 % 1009 - 504).collect();
    let mut trace = 0i64;
    for turn in 0..60_000usize {
        let start = 1 + turn * 187 % 3711;
        let size = 3 + turn * 67 % 257;
        let end = start + size;
        if turn % 2 == 0 {
            let saved = scores[start];
            scores.copy_within(start + 1..end, start);
            scores[end - 1] = saved;
        } else {
            let saved = scores[end - 1];
            scores.copy_within(start..end - 1, start + 1);
            scores[start] = saved;
        }
        trace += (1 + turn % 17) as i64 * i64::from(scores[start + turn % size]);
    }
    let folded: i64 = scores.iter().enumerate().map(|(i, v)| (1 + i % 251) as i64 * i64::from(*v)).sum();
    println!("{trace}\n{folded}");
}
