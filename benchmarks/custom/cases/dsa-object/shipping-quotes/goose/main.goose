import std;

struct Rate { cents: i64, }
struct Route { base: i64, extra: i64, }
var rates: Rate[>..] = [];
var routes: Route[>..] = [];

fn surcharge(rate: i64) -> i64 {
    if rate < 0 { return 0; }
    return rates[rate].cents;
}

fn main() {
    for k in 41 {
        rates.push(Rate { cents: 15 + k * 13 % 97 });
    }
    for i in 32768 {
        var extra: i64 = -1;
        if i % 4 != 0 { extra = i * 11 % 41; }
        routes.push(Route { base: 125 + i * 17 % 600, extra: extra });
    }
    var total: i64 = 0;
    for day in 80 {
        for q in 32768 {
            let idx = (q * 257 + day * 19) % 32768;
            total += (routes[idx].base + surcharge(routes[idx].extra)) * (1 + (q + day) % 7);
        }
    }
    print(total);
}
