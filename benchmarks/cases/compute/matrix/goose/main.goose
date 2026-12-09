import std;

// matrix (goose entry) -- naive i-j-k matrix multiply and transpose.
// Flat i64[>..] arrays in row-major order (index i * 128 + j).

fn main() {
    var a: i64[>..] = [];
    var b: i64[>..] = [];
    var c: i64[>..] = [];
    var ct: i64[>..] = [];

    for idx in 16384 {
        a.push(0);
        b.push(0);
        c.push(0);
        ct.push(0);
    }

    for i in 128 {
        for j in 128 {
            a[i * 128 + j] = ((i * 31 + j * 7 + 3) % 10007) - 5000;
            b[i * 128 + j] = ((i * 17 + j * 13 + 11) % 10007) - 5000;
        }
    }

    for i in 128 {
        for j in 128 {
            for k in 128 {
                c[i * 128 + j] = c[i * 128 + j] + a[i * 128 + k] * b[k * 128 + j];
            }
        }
    }

    var total: i64 = 0;
    for idx in 16384 {
        let v: i64 = ((c[idx] % 65521) + 65521) % 65521;
        total = (total * 31 + v) % 65521;
    }

    for i in 128 {
        for j in 128 {
            ct[j * 128 + i] = c[i * 128 + j];
        }
    }

    for idx in 16384 {
        let v: i64 = ((ct[idx] % 65521) + 65521) % 65521;
        total = (total * 31 + v) % 65521;
    }

    print(128);
    print(total);
}
