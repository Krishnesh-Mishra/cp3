import net from 'node:net';
import { once } from 'node:events';
const socket=net.createConnection({host:"127.0.0.1",port:Number(process.env.CP3_MEMTIER_PORT)});
await once(socket,"connect");
let buffered=Buffer.alloc(0);
const chunks=socket[Symbol.asyncIterator]();
async function more(){const chunk=await chunks.next();if(chunk.done)throw Error("connection closed");buffered=Buffer.concat([buffered,chunk.value]);}
async function line(){let end;while((end=buffered.indexOf("\r\n"))<0)await more();const value=buffered.subarray(0,end).toString();buffered=buffered.subarray(end+2);return value;}
async function command(...args){let request=`*${args.length}\r\n`;for(const arg of args)request+=`$${Buffer.byteLength(arg)}\r\n${arg}\r\n`;socket.write(request);const header=await line();if(header[0]==="+")return header.slice(1);if(header[0]==="$"){const n=Number(header.slice(1));while(buffered.length<n+2)await more();const value=buffered.subarray(0,n).toString();if(buffered.subarray(n,n+2).toString()!=="\r\n")throw Error("invalid reply");buffered=buffered.subarray(n+2);return value;}throw Error("Unexpected reply");}
const value="abcdefghijklmnopqrstuvwxyz012345";let sets=0,gets=0;
for(let i=1;i<=64;i++){const key=`cp3:memtier:${i}`;if(await command("SET",key,value)!=="OK")throw Error("SET failed");sets++;for(let j=0;j<3;j++){if(await command("GET",key)!==value)throw Error("GET mismatch");gets++;}}
socket.end();console.log(`sets=${sets} gets=${gets} verified=${gets}`);
