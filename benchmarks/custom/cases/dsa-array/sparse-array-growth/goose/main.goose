import std;

fn main() {
    let period: i64 = 257;
    var values: i64[>..] = [];
    for i in 4000000 {
        if i % period == 0 { values.push(i); }
    }
    var checksum: i64 = 0;
    for value in values { checksum += value; }
    print(values.len);
    print(checksum);
}
