import math
import sys
year=365.24
solar=4.0*math.pi*math.pi
b=[
    [0.0,0.0,0.0,0.0,0.0,0.0,1.0],
    [4.84143144246472090,-1.16032004402742839,-0.103622044471123109,0.00166007664274403694,0.00769901118419740425,-0.0000690460016972063023,0.000954791938424326609],
    [8.34336671824457987,4.12479856412430479,-0.403523417114321381,-0.00276742510726862411,0.00499852801234917238,0.0000230417297573763929,0.000285885980666130812],
    [12.8943695621391310,-15.1111514016986312,-0.223307578892655734,0.00296460137564761618,0.00237847173959480950,-0.0000296589568540237556,0.0000436624404335156298],
    [15.3796971148509165,-25.9193146099879641,0.179258772950371181,0.00268067772490389322,0.00162824170038242295,-0.0000951592254519715870,0.0000515138902046611451]
]
for p in b:
    for i in (3,4,5): p[i]*=year
    p[6]*=solar
for i in (3,4,5):
    b[0][i]=-sum(p[i]*p[6] for p in b)/solar
def advance():
    for i,p in enumerate(b):
        for q in b[i+1:]:
            dx,dy,dz=(p[j]-q[j] for j in range(3))
            d2=dx*dx+dy*dy+dz*dz
            scale=.01/(d2*math.sqrt(d2))
            a,other=scale*q[6],scale*p[6]
            for j,d in enumerate((dx,dy,dz)):
                p[j+3]-=d*a
                q[j+3]+=d*other
    for p in b:
        for j in range(3): p[j]+=.01*p[j+3]
def energy():
    total=0.0
    for i,p in enumerate(b):
        total+=.5*p[6]*(p[3]*p[3]+p[4]*p[4]+p[5]*p[5])
        for q in b[i+1:]:
            dx,dy,dz=(p[j]-q[j] for j in range(3))
            total-=p[6]*q[6]/math.sqrt(dx*dx+dy*dy+dz*dz)
    return total
print(f"{energy():.9f}")
for _ in range(int(sys.argv[1])): advance()
print(f"{energy():.9f}")
