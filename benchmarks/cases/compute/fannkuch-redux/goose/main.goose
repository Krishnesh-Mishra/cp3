import std;

fn main() {
    var perm: i64[>..] = [];
    for i in 11 {
        perm.push(i + 1);
    }
    var temp: i64[>..] = [];
    for i in 11 {
        temp.push(0);
    }
    var count: i64[>..] = [];
    for i in 12 {
        count.push(0);
    }
    var m_init: i64 = 1;
    while m_init <= 11 {
        count[m_init] = m_init;
        m_init += 1;
    }
    var fact: i64 = 1;
    var fi: i64 = 2;
    while fi <= 11 {
        fact = fact * fi;
        fi += 1;
    }
    var max_flips: i64 = 0;
    var total: i64 = 0;
    var p: i64 = 0;
    while p < fact {
        var i: i64 = 0;
        while i < 11 {
            temp[i] = perm[i];
            i += 1;
        }
        var flips: i64 = 0;
        while temp[0] != 1 {
            let k = temp[0];
            var lo: i64 = 0;
            var hi = k - 1;
            while lo < hi {
                let t = temp[lo];
                temp[lo] = temp[hi];
                temp[hi] = t;
                lo += 1;
                hi -= 1;
            }
            flips += 1;
        }
        if flips > max_flips {
            max_flips = flips;
        }
        if p % 2 == 0 {
            total = (total * 31 + flips) % 65521;
        } else {
            total = ((total * 31 - flips) % 65521 + 65521) % 65521;
        }
        if p + 1 < fact {
            var m: i64 = 2;
            while m <= 11 {
                let first = perm[0];
                var j: i64 = 0;
                while j < m - 1 {
                    perm[j] = perm[j + 1];
                    j += 1;
                }
                perm[m - 1] = first;
                if count[m] > 1 {
                    count[m] = count[m] - 1;
                    break;
                }
                count[m] = m;
                m += 1;
            }
        }
        p += 1;
    }
    print(max_flips);
    print(total);
}
