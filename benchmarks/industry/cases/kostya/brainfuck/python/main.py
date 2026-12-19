import os
import sys
def interpret(text,quiet):
    ops=[];targets=[];stack=[]
    for c in text:
        if c not in "+-<>.[]": continue
        at=len(ops);ops.append(c);targets.append(0)
        if c=="[":stack.append(at)
        elif c=="]":
            start=stack.pop();targets[start]=at;targets[at]=start
    if stack:raise ValueError("unmatched bracket")
    cells=[0];pos=pc=s1=s2=0
    while pc<len(ops):
        c=ops[pc]
        if c=="+":cells[pos]+=1
        elif c=="-":cells[pos]-=1
        elif c==">":
            pos+=1
            if pos==len(cells):cells.extend([0]*len(cells))
        elif c=="<":
            pos-=1
            if pos<0:raise ValueError("negative tape")
        elif c==".":
            if quiet:
                s1=(s1+cells[pos])%255;s2=(s2+s1)%255
            else:sys.stdout.buffer.write(bytes([cells[pos]&255]))
        elif c=="[" and cells[pos]<=0:pc=targets[pc]
        elif c=="]" and cells[pos]>0:pc=targets[pc]
        pc+=1
    return s2*256+s1
assert interpret("++[>++[>+++<-]<-]>>.",True)==3084
source=open(sys.argv[1]).read();quiet="QUIET" in os.environ;phase="CP3_KOSTYA_PHASE" in os.environ
if phase:print("@@kostya:start",file=sys.stderr,flush=True)
result=interpret(source,quiet)
if phase:print("@@kostya:stop",file=sys.stderr,flush=True)
if quiet: print("Output checksum:",result)
