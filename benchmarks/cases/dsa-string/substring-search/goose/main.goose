import std;

fn main() {
    var text: u8[>..] = [];
    for i in 1024 {
        text.append("abcde01234");
    }
    var checksum: i64 = 0;
    for i in 500000 {
        let start = i % 127;
        let end = 2048 + i % 251;
        let part = text[start..end];
        checksum += find(part, "01234");
        checksum += rfind(part, "abcde");
    }
    print(checksum);
}
