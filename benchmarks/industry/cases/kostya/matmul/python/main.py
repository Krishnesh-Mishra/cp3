import os
import sys
def matrix(n,seed):
    t=seed/n/n
    return [t*(i-j)*(i+j) for i in range(n) for j in range(n)]
def calc(size):
    half=size//2;n=half*2;a=matrix(n,1.0);b=matrix(n,2.0)
    t=[b[j*n+i] for i in range(n) for j in range(n)];d=[0.0]*(n*n)
    for i in range(n):
        for j in range(n):
            v=0.0
            for k in range(n):v+=a[i*n+k]*t[j*n+k]
            d[i*n+j]=v
    return d[half*n+half]
assert abs(calc(101)+18.67)<.1
phase="CP3_KOSTYA_PHASE" in os.environ
if phase:print("@@kostya:start",file=sys.stderr,flush=True)
result=calc(int(sys.argv[1]))
if phase:print("@@kostya:stop",file=sys.stderr,flush=True)
print(result)
