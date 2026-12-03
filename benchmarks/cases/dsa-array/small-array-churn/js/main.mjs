function makeTriple(value) {
  return [value, value + 1, value + 2];
}

let total = 0;
for (let i = 0; i < 3_000_000; i++) {
  const values = makeTriple(i);
  total += values[0] + values[1] + values[2];
}
console.log(total);
