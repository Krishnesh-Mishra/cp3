// binary-serialization (goose entry) -- generate 80,000 records, encode
// them two-pass into one exact-size byte array (little-endian shifts over a
// resized u8[>..]), decode sequentially verifying every field (floats by
// raw bits), and fold.
//
// Build:  goose build -o binary-serialization.exe main.goose
// Run:    binary-serialization.exe
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.
//
// The vendored binary.goose helpers are checked readers for u16le/u32le/
// bytes only (no i32/f64 reads, no writers), so the reads below mirror
// their shift pattern and the writes/reads for i32/f64 are written out.
// Raw f64 bits come from the bytes_of(f64[1]) pattern used by the vendored
// json.goose bits_of (`as!` from f64 to u64 is a numeric conversion in
// goose, not a bit reinterpret). Tags are the fixed two-byte strings
// "t0".."t3", regenerated from tagCount for verification; name bytes are
// stored per record in the Rec array as a u8[..16] (goose array elements
// may not be resizable, and "rec-79999" is 9 bytes). The encode buffer is
// sized once with resize(total, 0); growth of resize needs the fill value.
import std;

let RECORDS: i64 = 80000;
let MOD: i64 = 1000000007;
let MOD_SMALL: i64 = 1000003;

struct Rec {
    id: i64,
    score: f64,
    tagCount: i64,
    hasOpt: bool,
    opt: f64,
    name: u8[..16],
}

fn bits_of(x: f64) -> u64 {
    let a: f64[1] = [x];
    let b = bytes_of(a);
    return b[0] | (b[1] as u64) << 8 | (b[2] as u64) << 16 | (b[3] as u64) << 24 |
        (b[4] as u64) << 32 | (b[5] as u64) << 40 | (b[6] as u64) << 48 | (b[7] as u64) << 56;
}

fn put_u16(buf: u8[:], pos: i64, v: u64) -> i64 {
    buf[pos] = (v & 255) as u8;
    buf[pos + 1] = ((v >> 8) & 255) as u8;
    return pos + 2;
}

fn put_u32(buf: u8[:], pos: i64, v: u64) -> i64 {
    buf[pos] = (v & 255) as u8;
    buf[pos + 1] = ((v >> 8) & 255) as u8;
    buf[pos + 2] = ((v >> 16) & 255) as u8;
    buf[pos + 3] = ((v >> 24) & 255) as u8;
    return pos + 4;
}

fn put_u64(buf: u8[:], pos: i64, v: u64) -> i64 {
    var p = pos;
    var x = v;
    var k: i64 = 0;
    while k < 8 {
        buf[p] = (x & 255) as u8;
        x >>= 8;
        p += 1;
        k += 1;
    }
    return p;
}

fn put_bytes(buf: u8[:], pos: i64, b: u8[:]) -> i64 {
    var p = pos;
    var k: i64 = 0;
    while k < b.len {
        buf[p] = b[k];
        p += 1;
        k += 1;
    }
    return p;
}

fn get_u16(buf: u8[:], pos: i64) -> u64 {
    return buf[pos] | (buf[pos + 1] as u64) << 8;
}

fn get_u32(buf: u8[:], pos: i64) -> u64 {
    return buf[pos] | (buf[pos + 1] as u64) << 8 |
        (buf[pos + 2] as u64) << 16 | (buf[pos + 3] as u64) << 24;
}

fn get_u64(buf: u8[:], pos: i64) -> u64 {
    var v: u64 = 0;
    var k: i64 = 0;
    while k < 8 {
        v |= (buf[pos + k] as u64) << (8 * k);
        k += 1;
    }
    return v;
}

fn fold_bits(h: i64, bits: u64) -> i64 {
    let lo = (bits & 4294967295) as i64;
    let hi = (bits >> 32) as i64;
    return (h * 31 + lo % MOD_SMALL + hi % MOD_SMALL) % MOD;
}

fn main() {
    var records: Rec[>..] = [];
    var i: i64 = 0;
    while i < RECORDS {
        var name: u8[..16] = [];
        name.append("rec-");
        format(name, i);
        var sm: i64 = (i * 37) % 100000;
        var om: i64 = (i * 53) % 10000;
        records.push(Rec {
            id: i,
            score: sm / 1000.0,
            tagCount: i % 5,
            hasOpt: i % 3 == 0,
            opt: om / 1000.0,
            name: name,
        });
        i += 1;
    }

    var total: i64 = 4;
    var idx: i64 = 0;
    while idx < records.len {
        let r = records[idx];
        total += 1 + 4 + 8 + 2 + r.name.len;
        var t: i64 = 0;
        while t < r.tagCount {
            total += 2 + 2;
            t += 1;
        }
        if r.hasOpt { total += 8; }
        idx += 1;
    }

    var buf: u8[>..] = [];
    buf.resize(total, 0);
    var pos: i64 = 0;
    pos = put_u32(buf[..], pos, RECORDS as u64);
    idx = 0;
    while idx < records.len {
        let r = records[idx];
        var flags: i64 = r.tagCount * 2;
        if r.hasOpt { flags += 1; }
        buf[pos] = flags as u8;
        pos += 1;
        pos = put_u32(buf[..], pos, r.id as u64);
        pos = put_u64(buf[..], pos, bits_of(r.score));
        pos = put_u16(buf[..], pos, r.name.len as u64);
        pos = put_bytes(buf[..], pos, r.name[..]);
        var t: i64 = 0;
        while t < r.tagCount {
            pos = put_u16(buf[..], pos, 2);
            buf[pos] = 't';
            pos += 1;
            buf[pos] = ('0' + t) as u8;
            pos += 1;
            t += 1;
        }
        if r.hasOpt {
            pos = put_u64(buf[..], pos, bits_of(r.opt));
        }
        idx += 1;
    }
    assert(pos == total);

    let encodedLength: i64 = buf.len;
    var idSum: i64 = 0;
    var bitsFold: i64 = 0;
    var nameHash: i64 = 0;

    pos = 0;
    assert(get_u32(buf[..], pos) == RECORDS as u64);
    pos += 4;
    idx = 0;
    while idx < records.len {
        let r = records[idx];
        var wantFlags: i64 = r.tagCount * 2;
        if r.hasOpt { wantFlags += 1; }
        assert(buf[pos] == wantFlags as u8);
        pos += 1;
        let did = get_u32(buf[..], pos) as i64;
        pos += 4;
        assert(did == r.id);
        idSum = (idSum + did) % MOD;
        let bits = get_u64(buf[..], pos);
        pos += 8;
        assert(bits == bits_of(r.score));
        bitsFold = fold_bits(bitsFold, bits);
        let nameLen = get_u16(buf[..], pos) as i64;
        pos += 2;
        assert(nameLen == r.name.len);
        var k: i64 = 0;
        while k < nameLen {
            assert(buf[pos] == r.name[k]);
            nameHash = (nameHash * 31 + buf[pos]) % MOD_SMALL;
            pos += 1;
            k += 1;
        }
        var t: i64 = 0;
        while t < r.tagCount {
            let tagLen = get_u16(buf[..], pos) as i64;
            pos += 2;
            assert(tagLen == 2);
            assert(buf[pos] == 't');
            nameHash = (nameHash * 31 + buf[pos]) % MOD_SMALL;
            pos += 1;
            assert(buf[pos] == ('0' + t) as u8);
            nameHash = (nameHash * 31 + buf[pos]) % MOD_SMALL;
            pos += 1;
            t += 1;
        }
        if r.hasOpt {
            let obits = get_u64(buf[..], pos);
            pos += 8;
            assert(obits == bits_of(r.opt));
            bitsFold = fold_bits(bitsFold, obits);
        }
        idx += 1;
    }
    assert(pos == buf.len);

    print(encodedLength);
    print(idSum);
    print(bitsFold);
    print(nameHash);
}
