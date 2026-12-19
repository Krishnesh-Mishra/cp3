import std;

// mandelbrot (goose entry) -- 600x600 Mandelbrot escape-time grid folded per row.

fn main() {
    var total: i64 = 0;
    for y in 600 {
        let ci: f64 = (2.0 * y / 600.0) - 1.0;
        var rowInside: i64 = 0;
        for x in 600 {
            let cr: f64 = (1.5 * x / 600.0) - 1.5;
            var zr: f64 = 0.0;
            var zi: f64 = 0.0;
            var iter: i64 = 0;
            while iter < 50 && zr * zr + zi * zi <= 4.0 {
                let tmp: f64 = zr;
                zr = zr * zr - zi * zi + cr;
                zi = 2.0 * tmp * zi + ci;
                iter += 1;
            }
            if iter == 50 {
                rowInside += 1;
            }
        }
        total = (total * 31 + (rowInside % 65521)) % 65521;
    }
    print(600);
    print(total);
}
