import std;

fn classify(key: const u8[:]) -> i64 {
    if key == "a" { return 1; }
    if key == "aa" { return 2; }
    if key == "aaa" { return 3; }
    if key == "aaaa" { return 4; }
    if key == "aaaaa" { return 5; }
    if key == "aaaaaa" { return 6; }
    if key == "aaaaaaa" { return 7; }
    if key == "aaaaaaaa" { return 8; }
    if key == "aaaaaaaaa" { return 9; }
    if key == "aaaaaaaaaa" { return 10; }
    if key == "aaaaaaaaaaa" { return 11; }
    if key == "aaaaaaaaaaaa" { return 12; }
    if key == "aaaaaaaaaaaaa" { return 13; }
    if key == "aaaaaaaaaaaaaa" { return 14; }
    if key == "aaaaaaaaaaaaaaa" { return 15; }
    if key == "aaaaaaaaaaaaaaaa" { return 16; }
    return 17;
}

fn main() {
    let keys: const u8[:][17] = ["a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss"];
    var checksum: i64 = 0;
    for i in 2000000 {
        checksum += classify(keys[i % 17]);
    }
    print(checksum);
}
