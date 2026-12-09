fn main() {
    let text = "abcde01234".repeat(1024);
    let mut checksum = 0_u64;
    for i in 0..1_000_000 {
        let start = i % 127;
        let end = 2048 + i % 251;
        checksum += text[start..end].len() as u64;
        checksum += text[start..end].len() as u64;
    }
    println!("{checksum}");
}
