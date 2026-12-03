fn make_triple(value: i64) -> i64[>..] {
    var values: i64[>..] = [];
    values.push(value);
    values.push(value + 1);
    values.push(value + 2);
    return values;
}

fn main() {
    var total: i64 = 0;
    for i in 3000000 {
        let values = make_triple(i as i64);
        total += values[0] + values[1] + values[2];
    }
    print(total);
}
