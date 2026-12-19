#include <iostream>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
bool member(double cr, double ci) {
    double re = 0, im = 0, re2 = 0, im2 = 0;
    for (int iteration = 0; iteration < 50; ++iteration) {
        im = 2.0 * re * im + ci;
        re = re2 - im2 + cr;
        re2 = re * re; im2 = im * im;
        if (re2 + im2 > 4.0) return false;
    }
    return true;
}
int main(int argc, char** argv) {
    if (argc != 2) return 1;
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    int n = std::stoi(argv[1]), stride = (n + 7) / 8;
    std::vector<unsigned char> row(stride);
    std::cout << "P4\n" << n << ' ' << n << '\n';
    for (int y = 0; y < n; ++y) {
        double ci = 2.0 * y / n - 1.0;
        for (int b = 0; b < stride; ++b) {
            unsigned char packed = 0;
            for (int bit = 0; bit < 8; ++bit) {
                int x = b * 8 + bit;
                packed = (packed << 1) | (x < n && member(2.0 * x / n - 1.5, ci));
            }
            row[b] = packed;
        }
        std::cout.write(reinterpret_cast<const char*>(row.data()), row.size());
    }
}
