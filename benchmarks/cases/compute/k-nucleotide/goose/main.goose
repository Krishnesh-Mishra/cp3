// k-nucleotide (goose entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written flat array
// indexed by the base-4 code of each k-mer; no standard-library hash
// table is used.
//
// Expected output: 200000 then 32755.
import std;

const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var r: u64 = 99991;
    var seq: i64[>..] = [];
    var i: i64 = 0;
    while i < 200000 {
        r = xs_next(r);
        seq.push((r % 4) as i64);
        i += 1;
    }

    var total: i64 = 0;
    var k: i64 = 1;
    while k <= 4 {
        var size: i64 = 1;
        var t0: i64 = 0;
        while t0 < k {
            size = size * 4;
            t0 += 1;
        }
        var counts: i64[>..] = [];
        var z: i64 = 0;
        while z < size {
            counts.push(0);
            z += 1;
        }
        var pos: i64 = 0;
        while pos <= 200000 - k {
            var idx: i64 = 0;
            var t: i64 = 0;
            while t < k {
                idx = idx * 4 + seq[pos + t];
                t += 1;
            }
            counts[idx] += 1;
            pos += 1;
        }
        var maxIdx: i64 = 0;
        var maxCount: i64 = 0;
        var sIdx: i64 = 0;
        while sIdx < size {
            if counts[sIdx] > maxCount {
                maxCount = counts[sIdx];
                maxIdx = sIdx;
            }
            sIdx += 1;
        }
        var f: i64 = 0;
        while f < size {
            total = (total * 31 + (counts[f] % MOD)) % MOD;
            f += 1;
        }
        total = (total * 31 + maxIdx) % MOD;
        total = (total * 31 + (maxCount % MOD)) % MOD;
        k += 1;
    }

    print(200000);
    print(total);
}
