// binary-serialization (rust entry) -- generate 80,000 records, encode them
// two-pass into one exact-size Vec<u8> with to_le_bytes copies at offsets,
// decode sequentially verifying every field (floats by raw bits), and fold.
//
// Build:  rustc -O main.rs -o binary-serialization.exe
// Run:    binary-serialization.exe
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.

use std::convert::TryInto;

const RECORDS: usize = 80_000;
const MOD: i64 = 1_000_000_007;
const MOD_SMALL: i64 = 1_000_003;

struct Rec {
    id: i32,
    score: f64,
    name: Vec<u8>,
    tags: Vec<Vec<u8>>,
    has_opt: bool,
    opt: f64,
}

fn fold_bits(h: i64, bits: u64) -> i64 {
    let lo = (bits & 0xFFFF_FFFF) as i64;
    let hi = (bits >> 32) as i64;
    (h * 31 + lo % MOD_SMALL + hi % MOD_SMALL) % MOD
}

fn read_u64le(buf: &[u8], pos: usize) -> u64 {
    let b: [u8; 8] = buf[pos..pos + 8].try_into().unwrap();
    u64::from_le_bytes(b)
}

fn main() {
    let mut records: Vec<Rec> = Vec::with_capacity(RECORDS);
    for i in 0..RECORDS {
        let mut tags: Vec<Vec<u8>> = Vec::with_capacity(i % 5);
        for t in 0..(i % 5) {
            tags.push(format!("t{}", t).into_bytes());
        }
        let has_opt = i % 3 == 0;
        records.push(Rec {
            id: i as i32,
            score: ((i * 37) % 100000) as f64 / 1000.0,
            name: format!("rec-{}", i).into_bytes(),
            tags,
            has_opt,
            opt: if has_opt {
                ((i * 53) % 10000) as f64 / 1000.0
            } else {
                0.0
            },
        });
    }

    let mut size: usize = 4;
    for r in &records {
        size += 1 + 4 + 8 + 2 + r.name.len();
        for tag in &r.tags {
            size += 2 + tag.len();
        }
        if r.has_opt {
            size += 8;
        }
    }

    let mut buf = vec![0u8; size];
    let mut pos: usize = 0;
    buf[pos..pos + 4].copy_from_slice(&(RECORDS as u32).to_le_bytes());
    pos += 4;
    for r in &records {
        let flags = ((r.tags.len() as u8) << 1) | if r.has_opt { 1 } else { 0 };
        buf[pos] = flags;
        pos += 1;
        buf[pos..pos + 4].copy_from_slice(&r.id.to_le_bytes());
        pos += 4;
        buf[pos..pos + 8].copy_from_slice(&r.score.to_le_bytes());
        pos += 8;
        buf[pos..pos + 2].copy_from_slice(&(r.name.len() as u16).to_le_bytes());
        pos += 2;
        buf[pos..pos + r.name.len()].copy_from_slice(&r.name);
        pos += r.name.len();
        for tag in &r.tags {
            buf[pos..pos + 2].copy_from_slice(&(tag.len() as u16).to_le_bytes());
            pos += 2;
            buf[pos..pos + tag.len()].copy_from_slice(tag);
            pos += tag.len();
        }
        if r.has_opt {
            buf[pos..pos + 8].copy_from_slice(&r.opt.to_le_bytes());
            pos += 8;
        }
    }
    assert_eq!(pos, size);

    let encoded_length = buf.len() as i64;
    let mut id_sum: i64 = 0;
    let mut bits_fold: i64 = 0;
    let mut name_hash: i64 = 0;

    pos = 0;
    let count = u32::from_le_bytes(buf[pos..pos + 4].try_into().unwrap());
    pos += 4;
    assert_eq!(count as usize, RECORDS);
    for r in &records {
        let want_flags = ((r.tags.len() as u8) << 1) | if r.has_opt { 1 } else { 0 };
        assert_eq!(buf[pos], want_flags, "flags");
        pos += 1;
        let id = i32::from_le_bytes(buf[pos..pos + 4].try_into().unwrap());
        pos += 4;
        assert_eq!(id, r.id, "id");
        id_sum = (id_sum + id as i64) % MOD;
        let bits = read_u64le(&buf, pos);
        pos += 8;
        assert_eq!(bits, r.score.to_bits(), "score bits");
        bits_fold = fold_bits(bits_fold, bits);
        let name_len =
            u16::from_le_bytes(buf[pos..pos + 2].try_into().unwrap()) as usize;
        pos += 2;
        assert_eq!(name_len, r.name.len(), "name len");
        for k in 0..name_len {
            let b = buf[pos];
            assert_eq!(b, r.name[k], "name byte");
            name_hash = (name_hash * 31 + b as i64) % MOD_SMALL;
            pos += 1;
        }
        for tag in &r.tags {
            let tag_len =
                u16::from_le_bytes(buf[pos..pos + 2].try_into().unwrap()) as usize;
            pos += 2;
            assert_eq!(tag_len, tag.len(), "tag len");
            for k in 0..tag_len {
                let b = buf[pos];
                assert_eq!(b, tag[k], "tag byte");
                name_hash = (name_hash * 31 + b as i64) % MOD_SMALL;
                pos += 1;
            }
        }
        if r.has_opt {
            let bits = read_u64le(&buf, pos);
            pos += 8;
            assert_eq!(bits, r.opt.to_bits(), "opt bits");
            bits_fold = fold_bits(bits_fold, bits);
        }
    }
    assert_eq!(pos, buf.len(), "decode length");

    println!("{}", encoded_length);
    println!("{}", id_sum);
    println!("{}", bits_fold);
    println!("{}", name_hash);
}
