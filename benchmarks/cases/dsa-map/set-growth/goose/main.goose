import std;
import dictionary;

fn main() {
    let limit: i64 = 200000;
    var items: dictionary<i64, bool> = dictionary<i64, bool> {};
    reserve(&items, limit);
    for key in limit {
        insert(&items, key, true);
    }
    var checksum: i64 = 0;
    for key in limit {
        if contains(&items, key) { checksum += key; }
    }
    print(items.count);
    print(checksum);
}
