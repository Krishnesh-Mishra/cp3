const limit = 200_000;
const items = new Set();
for (let key = 0; key < limit; ++key) items.add(key);
let checksum = 0;
for (let key = 0; key < limit; ++key) {
    if (items.has(key)) checksum += key;
}
console.log(items.size);
console.log(checksum);
