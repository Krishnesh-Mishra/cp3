import std;

fn main() {
    var text: u8[>..] = [];
    for i in 1024 {
        text.append("abcde01234");
    }
    var checksum: u64 = 0;
    for i in 1000000 {
        let start = i % 127;
        let end = 2048 + i % 251;
        checksum += text[start..end].len as u64;
        checksum += text[start..end].len as u64;
    }
    print(checksum);
}
