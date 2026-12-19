class Cell {
  constructor(value) { this.value = value; }
}
function read(c) { return c.value; }
function middle(c) { return read(c); }
function outer(c) { return middle(c); }

let total = 0;
for (let i = 0; i < 5_000_000; i++) {
  const cell = new Cell(i);
  total += outer(cell);
}
console.log(total);
