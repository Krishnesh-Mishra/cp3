use std::collections::HashMap;

fn main() {
    const COUNT: i64 = 160_000;
    let mut total = 0;
    for i in 0..COUNT {
        let mut map = HashMap::new();
        for key in 0..i % 5 {
            map.insert(key, i * 17 + key);
        }
        let size = map.len() as i64;
        total += size + map.get(&(size - 1)).copied().unwrap_or(0);
    }
    println!("{total}");
}
