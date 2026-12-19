import fs from 'node:fs';
function interpret(text,quiet) {
  const ops=[],target=[],stack=[];
  for(const c of text){if(!"+-<>.[]".includes(c))continue;const at=ops.length;ops.push(c);target.push(0);if(c==="[")stack.push(at);if(c==="]"){const start=stack.pop();if(start===undefined)throw Error("unmatched bracket");target[start]=at;target[at]=start;}}
  if(stack.length)throw Error("unmatched bracket");
  const cells=[0];let pos=0,s1=0,s2=0;
  for(let pc=0;pc<ops.length;pc++)switch(ops[pc]){
    case "+":cells[pos]++;break;case "-":cells[pos]--;break;
    case ">":if(++pos===cells.length){const n=cells.length;for(let i=0;i<n;i++)cells.push(0);}break;
    case "<":if(--pos<0)throw Error("negative tape");break;
    case ".":if(quiet){s1=(s1+cells[pos])%255;s2=(s2+s1)%255;}else fs.writeSync(1,Buffer.from([cells[pos]&255]));break;
    case "[":if(cells[pos]<=0)pc=target[pc];break;
    case "]":if(cells[pos]>0)pc=target[pc];break;
  }
  return s2*256+s1;
}
if(interpret("++[>++[>+++<-]<-]>>.",true)!==3084)throw Error("self-test");
const source=fs.readFileSync(process.argv[2],"utf8"),quiet=process.env.QUIET,phase=process.env.CP3_KOSTYA_PHASE;
if(phase)console.error("@@kostya:start");const result=interpret(source,quiet);if(phase)console.error("@@kostya:stop");if(quiet)console.log("Output checksum:",result);
