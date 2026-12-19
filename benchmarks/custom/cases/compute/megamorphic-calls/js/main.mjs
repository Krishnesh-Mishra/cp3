// megamorphic-calls (js entry) -- mono vs megamorphic call sites. The mono
// phase fills an array of 200,000 Circles only and folds every area() through
// the shared call site; the mega phase refills the same fold with a mixed
// array of four shape classes.
//
// Run: node main.mjs
//
// Same workload and same output in every language entry (expected output in
// the task README). The mono call site is monomorphic for the JIT (one map);
// the mega call site is megamorphic (four maps), so the gap between the two
// loops is the inline-cache cost.

class Circle {
  constructor(radius) {
    this.radius = radius;
  }
  area() {
    return this.radius * this.radius;
  }
}

class Square {
  constructor(side) {
    this.side = side;
  }
  area() {
    return this.side * this.side;
  }
}

class Rect {
  constructor(width, height) {
    this.width = width;
    this.height = height;
  }
  area() {
    return this.width * this.height;
  }
}

class Triangle {
  constructor(base, height) {
    this.base = base;
    this.height = height;
  }
  area() {
    return Math.floor((this.base * this.height) / 2);
  }
}

const COUNT = 200_000;
const MOD = 65521;

const arrayMono = [];
for (let i = 0; i < COUNT; i++) {
  arrayMono.push(new Circle((i % 97) + 1));
}

let total = 0;
for (let i = 0; i < COUNT; i++) {
  const shape = arrayMono[i];
  total = (total * 31 + (shape.area() % MOD)) % MOD;
}

const arrayMega = [];
for (let i = 0; i < COUNT; i++) {
  const kind = i % 4;
  if (kind === 0) {
    arrayMega.push(new Circle((i % 97) + 1));
  } else if (kind === 1) {
    arrayMega.push(new Square((i % 89) + 1));
  } else if (kind === 2) {
    arrayMega.push(new Rect((i % 83) + 1, (i % 79) + 1));
  } else {
    arrayMega.push(new Triangle((i % 73) + 1, (i % 71) + 1));
  }
}

for (let i = 0; i < COUNT; i++) {
  const shape = arrayMega[i];
  total = (total * 31 + (shape.area() % MOD)) % MOD;
}

console.log(COUNT);
console.log(total);
