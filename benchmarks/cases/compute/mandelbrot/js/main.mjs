// mandelbrot (js entry) -- 600x600 Mandelbrot escape-time grid folded per row.

const SIZE = 600;
const MAX_ITER = 50;
const MOD = 65521;

let total = 0;
for (let y = 0; y < SIZE; ++y) {
    const ci = (2.0 * y / SIZE) - 1.0;
    let rowInside = 0;
    for (let x = 0; x < SIZE; ++x) {
        const cr = (1.5 * x / SIZE) - 1.5;
        let zr = 0.0;
        let zi = 0.0;
        let iter = 0;
        while (iter < MAX_ITER && zr * zr + zi * zi <= 4.0) {
            const tmp = zr;
            zr = zr * zr - zi * zi + cr;
            zi = 2.0 * tmp * zi + ci;
            iter = iter + 1;
        }
        if (iter === MAX_ITER) {
            rowInside = rowInside + 1;
        }
    }
    total = (total * 31 + (rowInside % MOD)) % MOD;
}
console.log(SIZE);
console.log(total);
