use std::io::{self, Write};
fn member(cr: f64, ci: f64) -> bool {
    let (mut re, mut im, mut rr, mut ii) = (0., 0., 0., 0.);
    for _ in 0..50 {
        im = 2. * re * im + ci;
        re = rr - ii + cr;
        rr = re * re;
        ii = im * im;
        if rr + ii > 4. {
            return false;
        }
    }
    true
}
fn main() -> io::Result<()> {
    let n: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut out = io::BufWriter::new(io::stdout().lock());
    writeln!(out, "P4\n{n} {n}")?;
    let mut row = vec![0u8; n.div_ceil(8)];
    for y in 0..n {
        row.fill(0);
        for x in 0..n {
            if member(
                2. * x as f64 / n as f64 - 1.5,
                2. * y as f64 / n as f64 - 1.,
            ) {
                row[x / 8] |= 128 >> (x % 8);
            }
        }
        out.write_all(&row)?;
    }
    out.flush()
}
