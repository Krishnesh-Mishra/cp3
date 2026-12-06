import std;
import dictionary;

fn main() {
    let limit: i64 = 10000;
    let removed: i64 = 6000;
    let width: i64 = 86;
    var storage: u8[>..] = [];
    let word = "set-key-";
    for index in limit {
        for repeat in 10 { storage.append(word); }
        var decimal = index;
        var digits: u8[6] = [48, 48, 48, 48, 48, 48];
        var digit = 5;
        while digit >= 0 {
            digits[digit] = (48 + decimal % 10) as u8;
            decimal /= 10;
            digit -= 1;
        }
        storage.append(digits[..]);
    }
    var items = dictionary<const u8[:], bool> {};
    var order: i64[>..] = [];
    for i in limit {
        insert(items, storage[i * width .. (i + 1) * width], true);
        order.push(i);
    }
    for i in removed {
        remove(items, storage[i * width .. (i + 1) * width]);
        order[i] = -1;
    }
    for i in removed {
        insert(items, storage[i * width .. (i + 1) * width], true);
        order.push(i);
    }
    var values: (const u8[:])[>..] = [];
    for i in order {
        if i >= 0 {
            let key = storage[i * width .. (i + 1) * width];
            if contains(items, key) { values.push(key); }
        }
    }
    var checksum: i64 = 0;
    for key in values {
        var suffix: i64 = 0;
        for byte in key[80..] { suffix = suffix * 10 + byte - 48; }
        checksum = (checksum * 31 + suffix) % 1000000007;
    }
    print(values.len);
    print(checksum);
}
