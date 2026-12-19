import std;

fn main() {
    var is_composite: i64[>..] = [];
    for i in 5000001 {
        is_composite.push(0);
    }
    is_composite[0] = 1;
    is_composite[1] = 1;
    // Odd-only marking below never touches even numbers, so every even
    // number from 4 up is composite and is marked up front.
    var even: i64 = 4;
    while even <= 5000000 {
        is_composite[even] = 1;
        even += 2;
    }
    var i: i64 = 3;
    while i * i <= 5000000 {
        if is_composite[i] == 0 {
            var j: i64 = i * i;
            while j <= 5000000 {
                is_composite[j] = 1;
                j += 2 * i;
            }
        }
        i += 2;
    }
    var pi: i64 = 0;
    var k: i64 = 2;
    while k <= 5000000 {
        if is_composite[k] == 0 {
            pi += 1;
        }
        k += 1;
    }
    var total: i64 = 0;
    var m: i64 = 2;
    while m <= 5000000 {
        if is_composite[m] == 0 {
            total = (total * 31 + (m % 65521)) % 65521;
        }
        m += 1;
    }
    print(pi);
    print(total);
}
