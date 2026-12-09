use std::thread;

fn make_values() -> Vec<i32> {
    let mut words: Vec<_> = "India is a Great Country".split(' ').collect();
    let (mut a, mut b) = (0, 1);
    let mut text = String::new();
    for i in 0..12_000 {
        for j in (1..words.len()).rev() {
            (a, b) = (b, (a + b) % 60);
            words.swap(j, a % (j + 1));
        }
        if i != 0 {
            text.push(' ');
        }
        text.push_str(&words.join(" "));
    }
    text.to_ascii_lowercase()
        .bytes()
        .filter(|&c| c != b' ')
        .map(|c| i32::from(c - b'a' + 1))
        .collect()
}

fn parallel_sort(values: &mut [i32]) -> Vec<i32> {
    let (left, right) = values.split_at_mut(values.len() / 2);
    thread::scope(|scope| {
        scope.spawn(|| left.sort());
        right.sort();
    });
    let mut merged = Vec::with_capacity(left.len() + right.len());
    let (mut i, mut j) = (0, 0);
    while i < left.len() && j < right.len() {
        if left[i] <= right[j] {
            merged.push(left[i]);
            i += 1;
        } else {
            merged.push(right[j]);
            j += 1;
        }
    }
    merged.extend_from_slice(&left[i..]);
    merged.extend_from_slice(&right[j..]);
    merged
}

fn main() {
    let mut values = make_values();
    if std::env::args().nth(1).as_deref() == Some("parallel") {
        values = parallel_sort(&mut values);
    } else {
        values.sort();
    }
    let checksum = values.iter().fold(0, |sum, value| (sum * 31 + value) % 65_521);
    println!("{}\n{checksum}", values.len());
}
