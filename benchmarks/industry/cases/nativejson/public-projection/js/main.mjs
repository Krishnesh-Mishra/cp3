import fs from 'node:fs';
const source=fs.readFileSync(process.argv[2],"utf8");
function endValue(text,start){let i=start,depth=0,string=false,escaped=false;for(;i<text.length;i++){const c=text[i];if(string){if(escaped)escaped=false;else if(c==="\\")escaped=true;else if(c==='"'){string=false;if(depth===0)return i+1;}continue;}if(c==='"'){string=true;continue;}if(c==="{"||c==="[")depth++;else if(c==="}"||c==="]"){if(depth===0)return i;if(--depth===0)return i+1;}else if(depth===0&&(c===","||/\s/.test(c)))return i;}return i;}
const ws=i=>{while(/\s/.test(source[i]||""))i++;return i;};
function expect(i,c){i=ws(i);if(source[i]!==c)throw Error("invalid JSON");return i+1;}
let i=expect(0,"{"),positions=0,longitude=0,latitude=0;
while(source[ws(i)]!=="}"){i=ws(i);let end=endValue(source,i);const key=JSON.parse(source.slice(i,end));i=expect(end,":");if(key==="features"){i=expect(i,"[");while(source[ws(i)]!=="]"){i=ws(i);end=endValue(source,i);const feature=JSON.parse(source.slice(i,end));for(const ring of feature.geometry.coordinates)for(const [x,y] of ring){longitude+=Math.trunc(x*10000);latitude+=Math.trunc(y*10000);positions++;}i=ws(end);if(source[i]!==",")break;i++;}i=expect(i,"]");}else{i=ws(i);end=endValue(source,i);JSON.parse(source.slice(i,end));i=end;}i=ws(i);if(source[i]!==",")break;i++;}
expect(i,"}");console.log(positions);console.log(longitude);console.log(latitude);
