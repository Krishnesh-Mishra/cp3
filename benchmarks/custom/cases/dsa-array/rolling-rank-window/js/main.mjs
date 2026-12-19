const a = Array.from({length:4096}, (_,i)=>i*97%1009-504);
let trace=0, final=0;
for(let k=0;k<60000;k++){
  const p=1+k*187%3711, n=3+k*67%257;
  if(k%2===0){const v=a[p]; a.copyWithin(p,p+1,p+n); a[p+n-1]=v;}
  else {const v=a[p+n-1]; a.copyWithin(p+1,p,p+n-1);a[p]=v;}
  trace+=(1+k%17)*a[p+k%n];
}
for(let i=0;i<4096;i++) final+=(1+i%251)*a[i];
console.log(trace); console.log(final);
