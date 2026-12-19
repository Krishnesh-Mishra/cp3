import sys
from itertools import accumulate
alu="GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA"
seed=42
def draw():
    global seed
    seed=(seed*3877+29573)%139968
    return seed/139968.0
def emit(n,choose):
    line=[]
    for i in range(n):
        line.append(choose(i))
        if len(line)==60:
            print("".join(line))
            line.clear()
    if line: print("".join(line))
def random_sequence(n,alphabet,weights):
    sums=list(accumulate(weights))
    def choose(_):
        value=draw()
        j=0
        while j+1<len(sums) and value>=sums[j]: j+=1
        return alphabet[j]
    emit(n,choose)
n=int(sys.argv[1])
print(">ONE Homo sapiens alu")
emit(2*n,lambda i:alu[i%len(alu)])
print(">TWO IUB ambiguity codes")
random_sequence(3*n,"acgtBDHKMNRSVWY",[.27,.12,.12,.27]+[.02]*11)
print(">THREE Homo sapiens frequency")
random_sequence(5*n,"acgt",[.3029549426680,.1979883004921,.1975473066391,.3015094502008])
