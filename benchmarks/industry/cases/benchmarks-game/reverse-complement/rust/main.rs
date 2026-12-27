use std::io::{self, BufRead, Write};
fn emit(out: &mut impl Write, record: &mut Vec<u8>) -> io::Result<()> {
    record.reverse();
    for chunk in record.chunks(60) {
        out.write_all(chunk)?;
        out.write_all(b"\n")?;
    }
    record.clear();
    Ok(())
}
fn main() -> io::Result<()> {
    let mut table = [0u8; 256];
    for (&base, &other) in b"ACGTUMRWSYKVHDBN".iter().zip(b"TGCAAKYWSRMBDHVN") {
        table[base as usize] = other;
        table[base.to_ascii_lowercase() as usize] = other;
    }
    let mut out = io::BufWriter::new(io::stdout().lock());
    let mut record = Vec::new();
    for line in io::stdin().lock().lines() {
        let line = line?;
        if line.starts_with('>') {
            emit(&mut out, &mut record)?;
            writeln!(out, "{line}")?;
        } else {
            for symbol in line.bytes() {
                let base = table[symbol as usize];
                assert_ne!(base, 0);
                record.push(base);
            }
        }
    }
    emit(&mut out, &mut record)?;
    out.flush()
}
