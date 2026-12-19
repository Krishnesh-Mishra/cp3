function element(i,j) { const s=i+j; return 1/(s*(s+1)/2+i+1); }
function apply(input,output,transpose) {
  for(let i=0;i<input.length;i++) {
    let sum=0;
    for(let j=0;j<input.length;j++) sum+=(transpose?element(j,i):element(i,j))*input[j];
    output[i]=sum;
  }
}
function normal(input,output,scratch) { apply(input,scratch,false); apply(scratch,output,true); }
const n=Number(process.argv[2]), u=new Float64Array(n).fill(1), v=new Float64Array(n), scratch=new Float64Array(n);
for(let i=0;i<10;i++) { normal(u,v,scratch); normal(v,u,scratch); }
let uv=0,vv=0;
for(let i=0;i<n;i++) { uv+=u[i]*v[i]; vv+=v[i]*v[i]; }
console.log(Math.sqrt(uv/vv).toFixed(9));
