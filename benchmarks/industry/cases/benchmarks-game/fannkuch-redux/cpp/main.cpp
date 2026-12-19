#include <algorithm>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    int n = std::stoi(argv[1]), sign = 1, maximum = 0;
    std::int64_t checksum = 0;
    std::vector<int> perm(n), scratch(n), rotations(n + 1);
    std::iota(perm.begin(), perm.end(), 1);
    std::iota(rotations.begin(), rotations.end(), 0);
    while (true) {
        scratch = perm;
        int flips = 0;
        while (scratch[0] != 1) {
            std::reverse(scratch.begin(), scratch.begin() + scratch[0]);
            ++flips;
        }
        maximum = std::max(maximum, flips);
        checksum += sign * flips;
        sign = -sign;
        int width = 2;
        while (width <= n) {
            std::rotate(perm.begin(), perm.begin() + 1, perm.begin() + width);
            if (--rotations[width] > 0) break;
            rotations[width] = width;
            ++width;
        }
        if (width > n) break;
    }
    std::cout << checksum << "\nPfannkuchen(" << n << ") = " << maximum << '\n';
}
