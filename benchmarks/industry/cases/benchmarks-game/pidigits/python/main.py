import sys
n=int(sys.argv[1])
q,r,t,k=1,0,1,1
printed=0
line=""
while printed<n:
    three=(3*q+r)//t
    four=(4*q+r)//t
    if three==four:
        r=10*(r-three*t)
        q*=10
        line+=str(three)
        printed+=1
        if printed%10==0 or printed==n:
            print(f"{line:<10}\t:{printed}")
            line=""
    else:
        odd=2*k+1
        r=(r+2*q)*odd
        t*=odd
        q*=k
        k+=1
