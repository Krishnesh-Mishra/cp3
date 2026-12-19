import sys
from collections import defaultdict
def key(dna,p,k):
    value=0
    for i in range(k):
        value=value*4+"ACGT".index(dna[p+i].upper())
    return value
def counts(dna,k):
    result=defaultdict(int)
    for frame in range(k):
        for p in range(frame,len(dna)-k+1,k):
            result[key(dna,p,k)]+=1
    return result
def text(v,k):
    chars=[]
    for _ in range(k):
        chars.append("ACGT"[v%4])
        v>>=2
    return "".join(reversed(chars))
chunks=[]
active=False
for line in sys.stdin:
    line=line.rstrip("\r\n")
    if line.startswith(">"):
        if active: break
        active=line==">THREE" or line.startswith((">THREE ",">THREE\t"))
    elif active: chunks.append(line)
dna="".join(chunks)
for k in (1,2):
    frequencies=counts(dna,k)
    for code,n in sorted(frequencies.items(), key=lambda row:(-row[1],row[0])):
        print(f"{text(code,k)} {100.0*n/(len(dna)-k+1):.3f}")
    print()
for fragment in ("GGT","GGTA","GGTATT","GGTATTTTAATT","GGTATTTTAATTTATAGT"):
    print(f"{counts(dna,len(fragment))[key(fragment,0,len(fragment))]}\t{fragment}")
