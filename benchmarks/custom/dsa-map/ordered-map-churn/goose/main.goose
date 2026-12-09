import std;
import dictionary;

fn main() {
    let limit: i64 = 150000;
    let removed: i64 = 100000;
    let width: i64 = 86;
    var storage: u8[>..] = [];
    let word = "map-key-";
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
    var items = dictionary<const u8[:], i64> {};
    var order: i64[>..] = [];
    for i in limit {
        insert(items, storage[i * width .. (i + 1) * width], i);
        order.push(i);
    }
    for i in removed {
        remove(items, storage[i * width .. (i + 1) * width]);
        order[i] = -1;
    }
    for i in removed {
        insert(items, storage[i * width .. (i + 1) * width], i);
        order.push(i);
    }
    var values: i64[>..] = [];
    for i in order {
        if i >= 0 {
            let slot = dict_probe(items, storage[i * width .. (i + 1) * width]);
            if slot >= 0 { values.push(items.slots[slot].val); }
        }
    }
    var checksum: i64 = 0;
    for value in values { checksum = (checksum * 31 + value) % 1000000007; }
    print(values.len);
    print(checksum);
}
