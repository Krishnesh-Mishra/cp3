#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

int main() {
    constexpr int n = 4 * 1024 * 1024;
    std::vector<std::uint8_t> a(n), b(n);
    for (int i=0; i<n; i+=127) a[i] = 1 + i/127 % 251;
    for (int i=0; i<n; i+=131) b[i] = 1 + i/131 % 249;
    for (int k=0; k<512; ++k) {
        const int width = (256 + (29*k % 1024))*1024;
        const int pos = 37*k % 4096;
        const int step = 1 + (k*911 % 65536);
        switch (k % 4) {
          case 0: std::memmove(a.data()+pos+step, a.data()+pos, width); break;
          case 1: std::memmove(b.data()+pos, b.data()+pos+step, width); break;
          case 2: std::memmove(a.data()+n/2+pos, a.data()+pos, width); break;
          case 3: std::memmove(b.data()+pos, a.data()+n/2+pos, width); break;
        }
        a[k*65537 % n] = 1 + k % 251;
        b[k*32771 % n] = 1 + 3*k % 249;
    }
    for (const auto* buf : {&a, &b}) {
        std::int64_t total=0;
        for (int i=0; i<n; ++i) total += (1+i%251)*(*buf)[i];
        std::cout << total << '\n';
    }
}
