import fs from 'node:fs';
function member(cr,ci) {
  let re=0, im=0, re2=0, im2=0;
  for(let i=0;i<50;i++) {
    im=2*re*im+ci; re=re2-im2+cr; re2=re*re; im2=im*im;
    if(re2+im2>4) return false;
  }
  return true;
}
const n=Number(process.argv[2]), stride=Math.ceil(n/8), row=Buffer.alloc(stride);
fs.writeSync(1,`P4\n${n} ${n}\n`);
for(let y=0;y<n;y++) {
  const ci=2*y/n-1;
  for(let b=0;b<stride;b++) {
    let packed=0;
    for(let bit=0;bit<8;bit++) {
      const x=b*8+bit;
      packed=packed*2+Number(x<n && member(2*x/n-1.5,ci));
    }
    row[b]=packed;
  }
  fs.writeSync(1,row);
}
