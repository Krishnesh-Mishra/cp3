use std::collections::HashSet;

fn main() {
    const LIMIT: i64 = 200_000;
    let mut items = HashSet::with_capacity(LIMIT as usize);
    for key in 0..LIMIT {
        items.insert(key);
    }
    let mut checksum = 0_i64;
    for key in 0..LIMIT {
        if items.contains(&key) {
            checksum += key;
        }
    }
    println!("{}\n{checksum}", items.len());
}
