// zero-copy-buffer-slice (goose entry) -- 5,000,000 buf[a..a+128] views of
// length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Build:  goose build -o zero-copy-buffer-slice.exe main.goose
// Run:    zero-copy-buffer-slice.exe
//
// The view mechanism is the range slice buf[offset..offset+128] (the syntax
// used by the vendored stdlib binary reader): a zero-copy view into the
// parent array. The contrast case (dsa-array/buffer-copy) builds a fresh
// owning buffer per iteration; this case creates only views and reads three
// bytes.

let BIG = 8388608;
let VIEWS = 5000000;
let VIEW_LEN = 128;
let MOD = 1000000007;

fn main() {
    var buf: u8[>..] = [];
    var i: i64 = 0;
    while i < BIG {
        buf.push((32 + ((i * 31) % 95)) as u8);
        i += 1;
    }

    var state: i64 = 123456789;
    var total: i64 = 0;
    var v: i64 = 0;
    while v < VIEWS {
        state = (state * 1664525 + 1013904223) % 4294967296;
        let offset = state % (BIG - VIEW_LEN + 1);
        let view = buf[offset..offset + VIEW_LEN];
        let n = view.len;
        total = (total + view[0] + view[n / 2] + view[n - 1]) % MOD;
        v += 1;
    }

    print(VIEWS);
    print(total);
}
