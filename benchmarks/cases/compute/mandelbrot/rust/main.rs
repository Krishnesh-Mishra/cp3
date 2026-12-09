// mandelbrot (rust entry) -- 600x600 Mandelbrot escape-time grid folded per row.

const SIZE: i64 = 600;
const MAX_ITER: i64 = 50;
const MOD: i64 = 65521;

fn main() {
    let mut total: i64 = 0;
    for y in 0..SIZE {
        let ci: f64 = (2.0 * y as f64 / SIZE as f64) - 1.0;
        let mut row_inside: i64 = 0;
        for x in 0..SIZE {
            let cr: f64 = (1.5 * x as f64 / SIZE as f64) - 1.5;
            let mut zr: f64 = 0.0;
            let mut zi: f64 = 0.0;
            let mut iter: i64 = 0;
            while iter < MAX_ITER && zr * zr + zi * zi <= 4.0 {
                let tmp: f64 = zr;
                zr = zr * zr - zi * zi + cr;
                zi = 2.0 * tmp * zi + ci;
                iter += 1;
            }
            if iter == MAX_ITER {
                row_inside += 1;
            }
        }
        total = (total * 31 + (row_inside % MOD)) % MOD;
    }
    println!("{SIZE}\n{total}");
}
