use std::io::{self, Write};
const ALU:&[u8]=b"GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA";
fn sequence(out: &mut impl Write, n: usize, mut draw: impl FnMut(usize) -> u8) -> io::Result<()> {
    let mut line = [0u8; 60];
    for start in (0..n).step_by(60) {
        let len = (n - start).min(60);
        for (i, c) in line[..len].iter_mut().enumerate() {
            *c = draw(start + i);
        }
        out.write_all(&line[..len])?;
        out.write_all(b"\n")?;
    }
    Ok(())
}
fn random(
    out: &mut impl Write,
    n: usize,
    alphabet: &[u8],
    weights: &mut [f64],
    seed: &mut usize,
) -> io::Result<()> {
    for i in 1..weights.len() {
        weights[i] += weights[i - 1];
    }
    sequence(out, n, |_| {
        *seed = (*seed * 3877 + 29573) % 139968;
        let v = *seed as f64 / 139968.;
        alphabet[weights.partition_point(|&p| p <= v).min(alphabet.len() - 1)]
    })
}
fn main() -> io::Result<()> {
    let n: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut out = io::BufWriter::new(io::stdout().lock());
    let mut seed = 42;
    writeln!(out, ">ONE Homo sapiens alu")?;
    sequence(&mut out, 2 * n, |i| ALU[i % ALU.len()])?;
    writeln!(out, ">TWO IUB ambiguity codes")?;
    let mut weights = [0.02; 15];
    weights[..4].copy_from_slice(&[0.27, 0.12, 0.12, 0.27]);
    random(&mut out, 3 * n, b"acgtBDHKMNRSVWY", &mut weights, &mut seed)?;
    writeln!(out, ">THREE Homo sapiens frequency")?;
    random(
        &mut out,
        5 * n,
        b"acgt",
        &mut [
            0.3029549426680,
            0.1979883004921,
            0.1975473066391,
            0.3015094502008,
        ],
        &mut seed,
    )?;
    out.flush()
}
