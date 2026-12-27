use regex::bytes::Regex;
use std::io::{self, Read};
fn main() {
    let mut input = Vec::new();
    io::stdin().read_to_end(&mut input).unwrap();
    let initial = input.len();
    let mut dna = Regex::new(r">[^\n]*\n|\n")
        .unwrap()
        .replace_all(&input, &b""[..])
        .into_owned();
    let clean = dna.len();
    for pattern in [
        "agggtaaa|tttaccct",
        "[cgt]gggtaaa|tttaccc[acg]",
        "a[act]ggtaaa|tttacc[agt]t",
        "ag[act]gtaaa|tttac[agt]ct",
        "agg[act]taaa|ttta[agt]cct",
        "aggg[acg]aaa|ttt[cgt]ccct",
        "agggt[cgt]aa|tt[acg]accct",
        "agggta[cgt]a|t[acg]taccct",
        "agggtaa[cgt]|[acg]ttaccct",
    ] {
        println!(
            "{pattern} {}",
            Regex::new(pattern).unwrap().find_iter(&dna).count()
        );
    }
    for (pattern, replacement) in [
        ("tHa[Nt]", "<4>"),
        ("aND|caN|Ha[DS]|WaS", "<3>"),
        ("a[NSt]|BY", "<2>"),
        ("<[^>]*>", "|"),
        (r"\|[^|][^|]*\|", "-"),
    ] {
        dna = Regex::new(pattern)
            .unwrap()
            .replace_all(&dna, replacement.as_bytes())
            .into_owned();
    }
    println!("\n{initial}\n{clean}\n{}", dna.len());
}
