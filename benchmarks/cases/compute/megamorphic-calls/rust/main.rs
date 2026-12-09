// megamorphic-calls (rust entry) -- mono vs megamorphic call sites. The mono
// phase fills an array of 200,000 Circles only behind the Shape trait object
// and folds every area() through a &dyn Shape variable; the mega phase
// refills the same fold with a mixed array of four shape kinds behind
// Box<dyn Shape>.
//
// Build:  rustc --target x86_64-pc-windows-gnu -C opt-level=3 main.rs -o megamorphic-calls.exe
// Run:    megamorphic-calls.exe
//
// Same workload and same output in every language entry (expected output in
// the task README). Vec<Box<dyn Shape>> is the dynamic-dispatch shape in both
// phases; the mono loop sees one concrete type at its call site, the mega
// loop sees four.

trait Shape {
    fn area(&self) -> i64;
}

struct Circle {
    radius: i64,
}

impl Shape for Circle {
    fn area(&self) -> i64 {
        self.radius * self.radius
    }
}

struct Square {
    side: i64,
}

impl Shape for Square {
    fn area(&self) -> i64 {
        self.side * self.side
    }
}

struct Rect {
    width: i64,
    height: i64,
}

impl Shape for Rect {
    fn area(&self) -> i64 {
        self.width * self.height
    }
}

struct Triangle {
    base: i64,
    height: i64,
}

impl Shape for Triangle {
    fn area(&self) -> i64 {
        (self.base * self.height) / 2
    }
}

fn main() {
    const COUNT: i64 = 200_000;
    const MOD: i64 = 65521;

    let mut array_mono: Vec<Box<dyn Shape>> = Vec::with_capacity(COUNT as usize);
    for i in 0..COUNT {
        array_mono.push(Box::new(Circle { radius: i % 97 + 1 }));
    }

    let mut total: i64 = 0;
    for i in 0..COUNT {
        let shape: &dyn Shape = &*array_mono[i as usize];
        total = (total * 31 + (shape.area() % MOD)) % MOD;
    }

    let mut array_mega: Vec<Box<dyn Shape>> = Vec::with_capacity(COUNT as usize);
    for i in 0..COUNT {
        let kind = i % 4;
        if kind == 0 {
            array_mega.push(Box::new(Circle { radius: i % 97 + 1 }));
        } else if kind == 1 {
            array_mega.push(Box::new(Square { side: i % 89 + 1 }));
        } else if kind == 2 {
            array_mega.push(Box::new(Rect { width: i % 83 + 1, height: i % 79 + 1 }));
        } else {
            array_mega.push(Box::new(Triangle { base: i % 73 + 1, height: i % 71 + 1 }));
        }
    }

    for i in 0..COUNT {
        let shape: &dyn Shape = &*array_mega[i as usize];
        total = (total * 31 + (shape.area() % MOD)) % MOD;
    }

    println!("{COUNT}\n{total}");
}
