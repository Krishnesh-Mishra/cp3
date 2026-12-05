fn main() {
    const LIMIT: i64 = 4_000_000;
    const PERIOD: i64 = 257;
    let mut values = Vec::with_capacity(((LIMIT + PERIOD - 1) / PERIOD) as usize);
    for i in 0..LIMIT {
        if i % PERIOD == 0 {
            values.push(i);
        }
    }
    let checksum: i64 = values.iter().sum();
    println!("{}\n{checksum}", values.len());
}
