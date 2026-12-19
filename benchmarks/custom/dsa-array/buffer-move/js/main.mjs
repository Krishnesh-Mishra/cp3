const n = 4 * 1024 * 1024;
const a = Buffer.alloc(n), b = Buffer.alloc(n);
for (let i=0;i<n;i+=127) a[i]=1+Math.floor(i/127)%251;
for (let i=0;i<n;i+=131) b[i]=1+Math.floor(i/131)%249;
for (let k=0;k<512;++k) {
    const width=(256+29*k%1024)*1024, pos=37*k%4096, step=1+k*911%65536;
    switch (k%4) {
      case 0: a.copy(a,pos+step,pos,pos+width); break;
      case 1: b.copy(b,pos,pos+step,pos+step+width); break;
      case 2: a.copy(a,n/2+pos,pos,pos+width); break;
      case 3: a.copy(b,pos,n/2+pos,n/2+pos+width); break;
    }
    a[k*65537%n]=1+k%251;
    b[k*32771%n]=1+3*k%249;
}
for (const buf of [a,b]) {
    let total=0;
    for (let i=0;i<n;++i) total+=(1+i%251)*buf[i];
    console.log(total);
}
