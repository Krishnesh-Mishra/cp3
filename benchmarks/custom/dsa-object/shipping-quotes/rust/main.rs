struct Rate { cents: i64 }
struct Route<'a> { base: i64, extra: Option<&'a Rate> }
fn surcharge(rate: Option<&Rate>) -> i64 { rate.map_or(0, |r| r.cents) }

fn main() {
    let rates: Vec<_> = (0..41).map(|k| Rate { cents: 15 + k * 13 % 97 }).collect();
    let routes: Vec<_> = (0..32768usize).map(|i| Route {
        base: 125 + (i * 17 % 600) as i64,
        extra: if i % 4 == 0 { None } else { Some(&rates[i * 11 % 41]) },
    }).collect();
    let mut total = 0i64;
    for day in 0..80usize {
        for q in 0..32768usize {
            let r = &routes[(q * 257 + day * 19) % 32768];
            total += (r.base + surcharge(r.extra)) * (1 + (q + day) % 7) as i64;
        }
    }
    println!("{}", total);
}
