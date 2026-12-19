#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

using I = std::int64_t;
struct Rate { I cents; };
struct Route { I base; const Rate* extra; };
I surcharge(const Rate* rate) { return rate ? rate->cents : 0; }

int main() {
    std::array<Rate, 41> rates;
    for (I k = 0; k < 41; ++k) rates[k].cents = 15 + k * 13 % 97;
    std::vector<Route> routes;
    routes.reserve(32768);
    for (I i = 0; i < 32768; ++i)
        routes.push_back({125 + i * 17 % 600, i % 4 ? &rates[i * 11 % 41] : nullptr});
    I total = 0;
    for (I day = 0; day < 80; ++day) {
        for (I q = 0; q < 32768; ++q) {
            const auto& route = routes[(q * 257 + day * 19) % 32768];
            total += (route.base + surcharge(route.extra)) * (1 + (q + day) % 7);
        }
    }
    std::cout << total << '\n';
}
