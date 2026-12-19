class Rate { constructor(cents) { this.cents = cents; } }
class Route { constructor(base, extra) { this.base = base; this.extra = extra; } }
function surcharge(rate) { return rate === null ? 0 : rate.cents; }
const rates = Array.from({ length: 41 }, (_, k) => new Rate(15 + k * 13 % 97));
const routes = Array.from({ length: 32768 }, (_, i) =>
    new Route(125 + i * 17 % 600, i % 4 ? rates[i * 11 % 41] : null));
let total = 0;
for (let day = 0; day < 80; ++day) {
    for (let q = 0; q < routes.length; ++q) {
        const r = routes[(q * 257 + day * 19) % routes.length];
        total += (r.base + surcharge(r.extra)) * (1 + (q + day) % 7);
    }
}
console.log(total);
