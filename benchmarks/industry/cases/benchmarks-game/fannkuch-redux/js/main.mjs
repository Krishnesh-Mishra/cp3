const n=Number(process.argv[2]);
const perm=Array.from({length:n},(_,i)=>i+1), rotations=Array.from({length:n+1},(_,i)=>i);
const scratch=new Array(n);
let sign=1, checksum=0, maximum=0;
while(true) {
  for(let i=0;i<n;i++) scratch[i]=perm[i];
  let flips=0;
  while(scratch[0]!==1) {
    let low=0, high=scratch[0]-1;
    while(low<high) { const tmp=scratch[low]; scratch[low++]=scratch[high]; scratch[high--]=tmp; }
    flips++;
  }
  maximum=Math.max(maximum,flips);
  checksum+=sign*flips; sign=-sign;
  let width=2;
  while(width<=n) {
    const first=perm[0];
    for(let i=1;i<width;i++) perm[i-1]=perm[i];
    perm[width-1]=first;
    if(--rotations[width]>0) break;
    rotations[width]=width++;
  }
  if(width>n) break;
}
console.log(checksum);
console.log(`Pfannkuchen(${n}) = ${maximum}`);
