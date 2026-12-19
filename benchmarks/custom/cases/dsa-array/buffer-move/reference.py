"""Untimed independent oracle: explicitly snapshot each source byte window."""
SIZE=1<<22
def oracle():
    data=[bytearray(SIZE),bytearray(SIZE)]
    for which,(stride,modulus) in enumerate([(127,251),(131,249)]):
        for j,at in enumerate(range(0,SIZE,stride)):
            data[which][at]=1+j%modulus
    for k in range(512):
        p=37*k%4096
        d=1+911*k%65536
        count=1024*(256+(29*k)%1024)
        src,start,dst,end=((0,p,0,p+d),(1,p+d,1,p),(0,p,0,SIZE//2+p),
                           (0,SIZE//2+p,1,p))[k%4]
        source_snapshot=bytes(data[src][start:start+count])
        data[dst][end:end+count]=source_snapshot
        for which,stride,mark in [(0,65537,1+k%251),(1,32771,1+3*k%249)]:
            data[which][k*stride%SIZE]=mark
    # Group by position modulo 251 rather than using the hot-loop checksum.
    return [sum((offset+1)*sum(buf[offset::251]) for offset in range(251))
            for buf in data]
if __name__=="__main__":
    print(*oracle(),sep="\n")
