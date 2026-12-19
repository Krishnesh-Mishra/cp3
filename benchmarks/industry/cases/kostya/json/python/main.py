import json
import os
import re
import sys
decoder=json.JSONDecoder()
def mean(text):
    # Decode only a single coordinate record at a time.
    whitespace=re.compile(r"\s*")
    def ws(i):return whitespace.match(text,i).end()
    def expect(i,c):
        i=ws(i)
        if text[i]!=c:raise ValueError("unexpected JSON token")
        return i+1
    i=expect(0,"{");totals=[0.0,0.0,0.0];n=0
    while text[ws(i)]!="}":
        name,i=decoder.raw_decode(text,ws(i));i=expect(i,":")
        if name=="coordinates":
            i=expect(i,"[")
            while text[ws(i)]!="]":
                row,i=decoder.raw_decode(text,ws(i))
                for j,k in enumerate("xyz"):totals[j]+=row[k]
                n+=1;i=ws(i)
                if text[i]!=",":break
                i+=1
            i=expect(i,"]")
        else:_,i=decoder.raw_decode(text,ws(i))
        i=ws(i)
        if text[i]!=",":break
        i+=1
    expect(i,"}")
    if not n:raise ValueError("empty coordinates")
    return [v/n for v in totals]
assert mean('{"coordinates":[{"y":0.5,"x":2.0,"z":0.25}]}')==[2.0,.5,.25]
source=open(sys.argv[1]).read();phase="CP3_KOSTYA_PHASE" in os.environ
if phase:print("@@kostya:start",file=sys.stderr,flush=True)
result=mean(source)
if phase:print("@@kostya:stop",file=sys.stderr,flush=True)
print(*result)
