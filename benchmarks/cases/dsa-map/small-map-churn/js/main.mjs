let total = 0;
for (let i = 0; i < 160_000; i++) {
  const map = new Map();
  for (let key = 0; key < i % 5; key++) {
    map.set(key, i * 17 + key);
  }
  total += map.size + (map.get(map.size - 1) ?? 0);
}
console.log(total);
