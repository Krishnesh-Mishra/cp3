const limit = 4_000_000;
const period = 257;
const values = [];
for (let i = 0; i < limit; i++) {
    if (i % period === 0) values.push(i);
}
let checksum = 0;
for (const value of values) checksum += value;
console.log(values.length);
console.log(checksum);
