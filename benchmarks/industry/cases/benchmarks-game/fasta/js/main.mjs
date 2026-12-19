import fs from 'node:fs';
const alu="GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA";
let seed=42, pending="";
function draw(){seed=(seed*3877+29573)%139968;return seed/139968;}
function flush(){if(pending){fs.writeSync(1,pending);pending="";}}
function emit(line){pending+=line+"\n";if(pending.length>=65536)flush();}
function sequence(n,choose) {
  let line="";
  for(let i=0;i<n;i++) {line+=choose(i);if(line.length===60){emit(line);line="";}}
  if(line)emit(line);
}
function random(n,alphabet,weights) {
  for(let i=1;i<weights.length;i++) weights[i]+=weights[i-1];
  sequence(n,()=>{const value=draw();let j=0;while(j+1<weights.length&&value>=weights[j])j++;return alphabet[j];});
}
const n=Number(process.argv[2]);
emit(">ONE Homo sapiens alu");sequence(2*n,i=>alu[i%alu.length]);
emit(">TWO IUB ambiguity codes");random(3*n,"acgtBDHKMNRSVWY",[.27,.12,.12,.27,...Array(11).fill(.02)]);
emit(">THREE Homo sapiens frequency");random(5*n,"acgt",[.3029549426680,.1979883004921,.1975473066391,.3015094502008]);flush();
