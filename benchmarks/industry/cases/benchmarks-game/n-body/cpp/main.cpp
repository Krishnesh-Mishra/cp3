#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
constexpr double year = 365.24;
constexpr double solar = 4.0 * std::numbers::pi * std::numbers::pi;
struct Body { double x,y,z,vx,vy,vz,m; };
using Bodies = std::array<Body,5>;
void momentum(Bodies& b) {
    double px=0, py=0, pz=0;
    for (const auto& p : b) { px += p.vx*p.m; py += p.vy*p.m; pz += p.vz*p.m; }
    b[0].vx=-px/solar; b[0].vy=-py/solar; b[0].vz=-pz/solar;
}
void advance(Bodies& b) {
    for (int i=0;i<5;++i) for (int j=i+1;j<5;++j) {
        auto& p=b[i]; auto& q=b[j];
        double dx=p.x-q.x, dy=p.y-q.y, dz=p.z-q.z;
        double d2=dx*dx+dy*dy+dz*dz, scale=.01/(d2*std::sqrt(d2));
        double a=scale*q.m, other=scale*p.m;
        p.vx-=dx*a; p.vy-=dy*a; p.vz-=dz*a;
        q.vx+=dx*other; q.vy+=dy*other; q.vz+=dz*other;
    }
    for (auto& p : b) { p.x+=.01*p.vx; p.y+=.01*p.vy; p.z+=.01*p.vz; }
}
double energy(const Bodies& b) {
    double total=0;
    for (int i=0;i<5;++i) {
        const auto& p=b[i];
        total+=.5*p.m*(p.vx*p.vx+p.vy*p.vy+p.vz*p.vz);
        for(int j=i+1;j<5;++j) {
            const auto& q=b[j]; double dx=p.x-q.x,dy=p.y-q.y,dz=p.z-q.z;
            total-=p.m*q.m/std::sqrt(dx*dx+dy*dy+dz*dz);
        }
    }
    return total;
}
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    Bodies b={{
    {0.0,0.0,0.0,0.0,0.0,0.0,1.0},
    {4.84143144246472090,-1.16032004402742839,-0.103622044471123109,0.00166007664274403694,0.00769901118419740425,-0.0000690460016972063023,0.000954791938424326609},
    {8.34336671824457987,4.12479856412430479,-0.403523417114321381,-0.00276742510726862411,0.00499852801234917238,0.0000230417297573763929,0.000285885980666130812},
    {12.8943695621391310,-15.1111514016986312,-0.223307578892655734,0.00296460137564761618,0.00237847173959480950,-0.0000296589568540237556,0.0000436624404335156298},
    {15.3796971148509165,-25.9193146099879641,0.179258772950371181,0.00268067772490389322,0.00162824170038242295,-0.0000951592254519715870,0.0000515138902046611451}
    }};
    for (auto& p:b) { p.vx*=year; p.vy*=year; p.vz*=year; p.m*=solar; }
    momentum(b);
    std::cout<<std::fixed<<std::setprecision(9)<<energy(b)<<'\n';
    int steps=std::stoi(argv[1]);
    for(int i=0;i<steps;++i) advance(b);
    std::cout<<energy(b)<<'\n';
}
