import std;

let N = 4194304;

// std.copy_into visits first to last; reverse the traversal for a
// right-overlapping self move to implement the snapshot semantics.
fn move_within(buf: u8[:], dst: i64, src: i64, width: i64) {
    if dst > src && dst < src + width {
        var i = width;
        while i > 0 {
            i -= 1;
            buf[dst + i] = buf[src + i];
        }
    } else {
        for i in width { buf[dst + i] = buf[src + i]; }
    }
}
fn checksum(buf: u8[:]) -> i64 {
    var total: i64 = 0;
    for i in buf.len { total += (1 + i % 251) * (buf[i] as i64); }
    return total;
}
fn main() {
    var a: u8[>..<] = [];
    var b: u8[>..<] = [];
    a.resize(N, 0 as u8);
    b.resize(N, 0 as u8);
    var i: i64 = 0;
    while i < N { a[i] = (1 + (i / 127) % 251) as u8; i += 127; }
    i = 0;
    while i < N { b[i] = (1 + (i / 131) % 249) as u8; i += 131; }
    for k in 512 {
        let width = (256 + 29 * k % 1024) * 1024;
        let pos = 37 * k % 4096;
        let step = 1 + k * 911 % 65536;
        let kind = k % 4;
        if kind == 0 {
            move_within(a[..], pos + step, pos, width);
        } else if kind == 1 {
            move_within(b[..], pos, pos + step, width);
        } else if kind == 2 {
            move_within(a[..], N / 2 + pos, pos, width);
        } else {
            copy_into(b[pos..pos+width], a[N/2+pos..N/2+pos+width]);
        }
        a[k * 65537 % N] = (1 + k % 251) as u8;
        b[k * 32771 % N] = (1 + 3 * k % 249) as u8;
    }
    print(checksum(a[..]));
    print(checksum(b[..]));
}
