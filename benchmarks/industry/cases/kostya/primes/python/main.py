import os
import sys
def sieve(limit):
    mark=bytearray(limit+1);x=1
    while x*x<limit:
        y=1
        while y*y<limit:
            xx,yy=x*x,y*y;n=4*xx+yy
            if n<=limit and n%12 in (1,5):mark[n]^=1
            n=3*xx+yy
            if n<=limit and n%12==7:mark[n]^=1
            n=3*xx-yy
            if x>y and n<=limit and n%12==11:mark[n]^=1
            y+=1
        x+=1
    p=5
    while p*p<limit:
        if mark[p]:
            for n in range(p*p,limit,p*p):mark[n]=0
        p+=1
    return [2,3]+[n for n in range(5,limit+1) if mark[n]]
def find(limit,prefix):
    edges=[[0]*10];values=[0]
    for p in sieve(limit):
        at=0
        for char in str(p):
            d=int(char)
            if not edges[at][d]:
                edges[at][d]=len(values);values.append(0);edges.append([0]*10)
            at=edges[at][d]
        values[at]=p
    at=0
    for char in str(prefix):
        at=edges[at][int(char)]
        if not at:return []
    queue=[at];hits=[]
    for node in queue:
        if values[node]:hits.append(values[node])
        queue.extend(child for child in edges[node] if child)
    return hits
assert find(100,2)==[2,23,29]
phase="CP3_KOSTYA_PHASE" in os.environ
if phase:print("@@kostya:start",file=sys.stderr,flush=True)
result=find(*map(int,sys.argv[1:]))
if phase:print("@@kostya:stop",file=sys.stderr,flush=True)
print(result)
