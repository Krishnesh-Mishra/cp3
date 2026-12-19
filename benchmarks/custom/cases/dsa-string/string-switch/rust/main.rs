fn classify(key: &str) -> i64 {
    match key {
        "a" => 1,
        "aa" => 2,
        "aaa" => 3,
        "aaaa" => 4,
        "aaaaa" => 5,
        "aaaaaa" => 6,
        "aaaaaaa" => 7,
        "aaaaaaaa" => 8,
        "aaaaaaaaa" => 9,
        "aaaaaaaaaa" => 10,
        "aaaaaaaaaaa" => 11,
        "aaaaaaaaaaaa" => 12,
        "aaaaaaaaaaaaa" => 13,
        "aaaaaaaaaaaaaa" => 14,
        "aaaaaaaaaaaaaaa" => 15,
        "aaaaaaaaaaaaaaaa" => 16,
        _ => 17,
    }
}

fn main() {
    let keys = ["a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss"];
    let mut checksum = 0_i64;
    for i in 0..2_000_000 {
        checksum += classify(keys[i % keys.len()]);
    }
    println!("{checksum}");
}
