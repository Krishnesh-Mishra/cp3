const n=Number(process.argv[2]);
let q=1n,r=0n,t=1n,k=1n,printed=0,line="";
function floor(a,b){const v=a/b;return a<0n&&a%b!==0n?v-1n:v;}
while(printed<n) {
  const three=floor(3n*q+r,t), four=floor(4n*q+r,t);
  if(three===four) {
    r=10n*(r-three*t);q*=10n;line+=three.toString();printed++;
    if(printed%10===0||printed===n){console.log(`${line.padEnd(10," ")}\t:${printed}`);line="";}
  } else {
    const odd=2n*k+1n;r=(r+2n*q)*odd;t*=odd;q*=k++;
  }
}
