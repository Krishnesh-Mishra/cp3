#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>
int main() {
  std::vector<std::int32_t> a(4096);
  for (int i=0;i<4096;i++) a[i]=i*97%1009-504;
  std::int64_t trace=0, final=0;
  for (int k=0;k<60000;k++) {
    const int p=1+k*187%3711, n=3+k*67%257;
    auto b=a.data()+p;
    if(k%2==0) { auto v=b[0]; std::memmove(b,b+1,(n-1)*sizeof(*b)); b[n-1]=v; }
    else { auto v=b[n-1]; std::memmove(b+1,b,(n-1)*sizeof(*b)); b[0]=v; }
    trace+=(1+k%17)*b[k%n];
  }
  for(int i=0;i<4096;i++) final+=(1+i%251)*a[i];
  std::cout<<trace<<'\n'<<final<<'\n';
}
