fn make_triple(value: i64) -> Vec<i64> {
    vec![value, value + 1, value + 2]
}

fn main() {
    let mut total = 0i64;
    for i in 0..3_000_000 {
        let values = make_triple(i);
        total += values[0] + values[1] + values[2];
    }
    println!("{}", total);
}
