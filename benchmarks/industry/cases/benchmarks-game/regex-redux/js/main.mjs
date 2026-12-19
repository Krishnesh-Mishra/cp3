import fs from 'node:fs';
const input=fs.readFileSync(0,"utf8");
const initial=input.length;
let dna=input.replace(/>[^\n]*\n|\n/g,"");
const clean=dna.length;
const patterns=["agggtaaa|tttaccct","[cgt]gggtaaa|tttaccc[acg]","a[act]ggtaaa|tttacc[agt]t","ag[act]gtaaa|tttac[agt]ct","agg[act]taaa|ttta[agt]cct","aggg[acg]aaa|ttt[cgt]ccct","agggt[cgt]aa|tt[acg]accct","agggta[cgt]a|t[acg]taccct","agggtaa[cgt]|[acg]ttaccct"];
for(const pattern of patterns) console.log(pattern,(dna.match(new RegExp(pattern,"g"))||[]).length);
for(const [pattern,value] of [[/tHa[Nt]/g,"<4>"],[/aND|caN|Ha[DS]|WaS/g,"<3>"],[/a[NSt]|BY/g,"<2>"],[/<[^>]*>/g,"|"],[/\|[^|][^|]*\|/g,"-"]])
  dna=dna.replace(pattern,value);
console.log("");console.log(initial);console.log(clean);console.log(dna.length);
