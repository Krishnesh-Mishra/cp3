fn main() {
    let text = "abcde01234".repeat(1024);
    let mut checksum = 0_usize;
    for i in 0..500_000 {
        let start = i % 127;
        let end = 2048 + i % 251;
        let range = &text[start..end];
        checksum += range.find("01234").unwrap();
        checksum += range.rfind("abcde").unwrap();
    }
    println!("{checksum}");
}
