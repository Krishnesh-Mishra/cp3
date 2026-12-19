#include <cmath>
#include <iomanip>
#include <iostream>
#include <vector>
using Vec = std::vector<double>;
double element(int i, int j) {
    long long s = static_cast<long long>(i) + j;
    return 1.0 / (s * (s + 1) / 2 + i + 1);
}
void apply(const Vec& input, Vec& output, bool transpose) {
    int n = input.size();
    for (int i = 0; i < n; ++i) {
        double sum = 0;
        for (int j = 0; j < n; ++j)
            sum += (transpose ? element(j, i) : element(i, j)) * input[j];
        output[i] = sum;
    }
}
void normal(const Vec& input, Vec& output, Vec& scratch) {
    apply(input, scratch, false);
    apply(scratch, output, true);
}
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    int n = std::stoi(argv[1]);
    Vec u(n, 1.0), v(n), scratch(n);
    for (int i = 0; i < 10; ++i) { normal(u, v, scratch); normal(v, u, scratch); }
    double uv = 0, vv = 0;
    for (int i = 0; i < n; ++i) { uv += u[i] * v[i]; vv += v[i] * v[i]; }
    std::cout << std::fixed << std::setprecision(9) << std::sqrt(uv / vv) << '\n';
}
