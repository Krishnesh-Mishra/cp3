use std::collections::HashMap;
use std::io::{self, BufRead};
fn counts(dna: &[u8], k: usize) -> HashMap<&[u8], usize> {
    let mut map = HashMap::new();
    for frame in 0..k.min(dna.len()) {
        for word in dna[frame..].chunks_exact(k) {
            *map.entry(word).or_insert(0) += 1;
        }
    }
    map
}
fn main() {
    let mut dna = Vec::new();
    let mut active = false;
    for line in io::stdin().lock().lines() {
        let line = line.unwrap();
        if line.starts_with('>') {
            if active {
                break;
            }
            active = line.split_whitespace().next() == Some(">THREE");
        } else if active {
            dna.extend_from_slice(line.as_bytes());
        }
    }
    dna.make_ascii_uppercase();
    for k in [1, 2] {
        let mut rows: Vec<_> = counts(&dna, k).into_iter().collect();
        rows.sort_unstable_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(b.0)));
        for (word, count) in rows {
            println!(
                "{} {:.3}",
                std::str::from_utf8(word).unwrap(),
                100. * count as f64 / (dna.len() + 1 - k) as f64
            );
        }
        println!();
    }
    for word in [
        "GGT",
        "GGTA",
        "GGTATT",
        "GGTATTTTAATT",
        "GGTATTTTAATTTATAGT",
    ] {
        println!(
            "{}\t{word}",
            counts(&dna, word.len()).get(word.as_bytes()).unwrap_or(&0)
        );
    }
}
