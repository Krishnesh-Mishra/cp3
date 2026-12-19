import math
import sys
def element(i,j):
    s=i+j
    return 1.0 / (s*(s+1)//2+i+1)
def apply(inp,out,transpose):
    for i in range(len(inp)):
        total=0.0
        for j,value in enumerate(inp):
            total += (element(j,i) if transpose else element(i,j))*value
        out[i]=total
def normal(inp,out,scratch):
    apply(inp,scratch,False)
    apply(scratch,out,True)
n=int(sys.argv[1])
u,v,scratch=[1.0]*n,[0.0]*n,[0.0]*n
for _ in range(10):
    normal(u,v,scratch)
    normal(v,u,scratch)
print(f"{math.sqrt(sum(a*b for a,b in zip(u,v))/sum(b*b for b in v)):.9f}")
