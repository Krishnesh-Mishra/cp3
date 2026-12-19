import json
import math
import re
import sys
source=open(sys.argv[1]).read()
decoder=json.JSONDecoder()
space=re.compile(r"\s*")
def ws(i):return space.match(source,i).end()
def expect(i,c):
    i=ws(i)
    if source[i]!=c:raise ValueError("invalid JSON")
    return i+1
i=expect(0,"{")
positions=longitude=latitude=0
while source[ws(i)]!="}":
    key,i=decoder.raw_decode(source,ws(i));i=expect(i,":")
    if key=="features":
        i=expect(i,"[")
        while source[ws(i)]!="]":
            feature,i=decoder.raw_decode(source,ws(i))
            for ring in feature["geometry"]["coordinates"]:
                for x,y in ring:
                    longitude+=math.trunc(x*10000)
                    latitude+=math.trunc(y*10000)
                    positions+=1
            i=ws(i)
            if source[i]!=",":break
            i+=1
        i=expect(i,"]")
    else:_,i=decoder.raw_decode(source,ws(i))
    i=ws(i)
    if source[i]!=",":break
    i+=1
expect(i,"}")
print(positions,longitude,latitude,sep="\n")
