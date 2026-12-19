import sys
def member(cr,ci):
    re=im=re2=im2=0.0
    for _ in range(50):
        im=2.0*re*im+ci
        re=re2-im2+cr
        re2,im2=re*re,im*im
        if re2+im2>4:
            return False
    return True
n=int(sys.argv[1])
stride=(n+7)//8
output=sys.stdout.buffer
output.write(f"P4\n{n} {n}\n".encode())
row=bytearray(stride)
for y in range(n):
    ci=2.0*y/n-1.0
    for b in range(stride):
        packed=0
        for bit in range(8):
            x=b*8+bit
            packed=(packed<<1) | (x<n and member(2.0*x/n-1.5,ci))
        row[b]=packed
    output.write(row)
