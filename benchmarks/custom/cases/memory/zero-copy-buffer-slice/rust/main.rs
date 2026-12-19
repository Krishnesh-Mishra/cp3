// zero-copy-buffer-slice (rust entry) -- 5,000,000 &buf[a..a+128] views of
// length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Build:  rustc -O main.rs -o zero-copy-buffer-slice.exe
// Run:    zero-copy-buffer-slice.exe
//
// The view mechanism is the fat-pointer slice reference &buf[a..a+128]
// (zero-copy pointer+length into the Vec allocation). The contrast case
// (dsa-array/buffer-copy) builds a fresh owning Vec per iteration; this case
// creates only views and reads three bytes.

const BIG: usize = 8388608; // 8 MiB
const VIEWS: usize = 5000000;
const VIEW_LEN: usize = 128;
const MOD: i64 = 1000000007;
const LCG_RANGE: u32 = (BIG - VIEW_LEN + 1) as u32;

fn main() {
    let mut buf: Vec<u8> = vec![0; BIG];
    for i in 0..BIG {
        buf[i] = (32 + ((i * 31) % 95)) as u8;
    }

    let mut state: u32 = 123456789;
    let mut total: i64 = 0;
    for _ in 0..VIEWS {
        state = state.wrapping_mul(1664525).wrapping_add(1013904223);
        let offset = (state % LCG_RANGE) as usize;
        let view = &buf[offset..offset + VIEW_LEN];
        let n = view.len();
        total = (total + view[0] as i64 + view[n / 2] as i64 + view[n - 1] as i64) % MOD;
    }

    println!("{}", VIEWS);
    println!("{}", total);
}
