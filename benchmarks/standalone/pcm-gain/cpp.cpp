#include "pcm.h"
#include <array>
#include <cstdio>
int main() {
    std::array<int, 1026> a{};
    long long samples=0, clipped=0, digest=0;
    for(int r=0;r<2048;++r) {
        int n = r%3==0 ? 64 : r%3==1 ? 257 : 1024;
        a[0]=-919191; a[n+1]=818181;
        for(int i=0;i<n;++i) a[i+1]=(r*71+i*311)%65536-32768;
        clipped += pcm_gain(a.data()+1,n,385,-911);
        if(a[0]!=-919191 || a[n+1]!=818181) return 2;
        for(int i=0;i<n;++i) digest=(digest*131+a[i+1]+32768)%1000003;
        samples+=n;
    }
    std::printf("%lld %lld %lld\n",samples,clipped,digest);
}
