fn main() {
    let n: usize = 4 * 1024 * 1024;
    let mut a = vec![0u8;n];
    let mut b = vec![0u8;n];
    for i in (0..n).step_by(127) { a[i]=(1+i/127%251) as u8; }
    for i in (0..n).step_by(131) { b[i]=(1+i/131%249) as u8; }
    for k in 0..512 {
        let width=(256+29*k%1024)*1024;
        let pos=37*k%4096;
        let step=1+k*911%65536;
        match k%4 {
            0 => a.copy_within(pos..pos+width,pos+step),
            1 => b.copy_within(pos+step..pos+step+width,pos),
            2 => a.copy_within(pos..pos+width,n/2+pos),
            _ => b[pos..pos+width].copy_from_slice(&a[n/2+pos..n/2+pos+width]),
        }
        a[k*65537%n]=(1+k%251) as u8;
        b[k*32771%n]=(1+3*k%249) as u8;
    }
    for buf in [&a,&b] {
        let sum: u64 = buf.iter().enumerate().map(|(i,x)| ((1+i%251) as u64)*(*x as u64)).sum();
        println!("{}",sum);
    }
}
