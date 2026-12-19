import readline from 'node:readline';
const lines=readline.createInterface({input:process.stdin,crlfDelay:Infinity});
let active=false, chunks=[];
for await(const line of lines) {
  if(line.startsWith(">")) {
    if(active) break;
    active=line===">THREE"||line.startsWith(">THREE ")||line.startsWith(">THREE\t");
  } else if(active) chunks.push(line);
}
const dna=chunks.join("").toUpperCase();
function key(text,p,k) {
  let code=0n;
  for(let i=0;i<k;i++) code=code*4n+BigInt("ACGT".indexOf(text[p+i]));
  return code;
}
function frequencies(text,k) {
  const counts=new Map();
  for(let frame=0;frame<k;frame++) for(let p=frame;p+k<=text.length;p+=k) {
    const v=key(text,p,k); counts.set(v,(counts.get(v)||0)+1);
  }
  return counts;
}
function text(v,k) {
  let out="";
  for(let i=0;i<k;i++){out="ACGT"[Number(v%4n)]+out;v>>=2n;}
  return out;
}
for(const k of [1,2]) {
  const rows=[...frequencies(dna,k)].sort((a,b)=>b[1]-a[1]||(a[0]<b[0]?-1:a[0]>b[0]?1:0));
  for(const [v,count] of rows) console.log(`${text(v,k)} ${(100*count/(dna.length-k+1)).toFixed(3)}`);
  console.log("");
}
for(const fragment of ["GGT","GGTA","GGTATT","GGTATTTTAATT","GGTATTTTAATTTATAGT"])
  console.log(`${frequencies(dna,fragment.length).get(key(fragment,0,fragment.length))||0}\t${fragment}`);
