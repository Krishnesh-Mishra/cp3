import readline from 'node:readline';
import fs from 'node:fs';
const lines=readline.createInterface({input:process.stdin,crlfDelay:Infinity});
const symbols="ACGTUMRWSYKVHDBNacgtumrwsykvhdbn", complement="TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN";
const map=Object.fromEntries([...symbols].map((symbol,i)=>[symbol,complement[i]]));
let record=[],active=false;
function emit() {
  let line="";
  for(let i=record.length-1;i>=0;i--) {
    const part=record[i];
    for(let j=part.length-1;j>=0;j--) {
      line+=map[part[j]];
      if(line.length===60){fs.writeSync(1,line+"\n");line="";}
    }
  }
  if(line) fs.writeSync(1,line+"\n");
  record=[];
}
for await(const line of lines) {
  if(line.startsWith(">")) {
    if(active) emit();
    active=true;fs.writeSync(1,line+"\n");
  } else {if(!active) throw Error("missing header"); record.push(line);}
}
if(active) emit();
