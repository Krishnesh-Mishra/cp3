#[link(name="pcm")]
extern "C" { fn pcm_gain(samples: *mut i32, count: usize, gain: i32, offset: i32) -> u32; }
fn main() {
    let mut a = [0i32; 1026];
    let (mut samples,mut clipped,mut digest) = (0i64,0i64,0i64);
    for r in 0..2048 {
        let n = [64,257,1024][r%3];
        a[0]=-919191; a[n+1]=818181;
        for i in 0..n { a[i+1]=((r*71+i*311)%65536) as i32-32768; }
        clipped+=unsafe { pcm_gain(a[1..].as_mut_ptr(),n,385,-911) } as i64;
        assert_eq!((a[0],a[n+1]),(-919191,818181));
        for &x in &a[1..=n] { digest=(digest*131+x as i64+32768)%1000003; }
        samples+=n as i64;
    }
    println!("{samples} {clipped} {digest}");
}
