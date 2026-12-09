// megamorphic-calls (goose entry) -- mono vs megamorphic call sites. The mono
// phase fills an array of 200,000 Circles only; the mega phase refills the
// same fold with a mixed array of four shape kinds. Both phases fold every
// area() through the same area() function below.
//
// Forced deviation: Goose has no OOP and no virtual/interface dispatch, so
// there is no per-kind method to dispatch to. Shapes are a kind-tagged
// struct (kind 0 = Circle, 1 = Square, 2 = Rect, 3 = Triangle; a/b are the
// shape's dimensions, b unused for Circle/Square) and area(shape) selects
// the formula on kind. The construction order, dimensions, formulas, loops
// and output are otherwise identical to every other entry.
import std;

struct Shape {
    kind: i64,
    a: i64,
    b: i64,
}

fn area(shape: Shape) -> i64 {
    if shape.kind == 0 {
        return shape.a * shape.a;
    } else if shape.kind == 1 {
        return shape.a * shape.a;
    } else if shape.kind == 2 {
        return shape.a * shape.b;
    } else {
        return (shape.a * shape.b) / 2;
    }
}

fn main() {
    var arrayMono: Shape[>..] = [];
    for i in 200000 {
        arrayMono.push(Shape { kind: 0, a: (i % 97) + 1, b: 0 });
    }

    var total: i64 = 0;
    for i in 200000 {
        let shape = arrayMono[i];
        total = (total * 31 + (area(shape) % 65521)) % 65521;
    }

    var arrayMega: Shape[>..] = [];
    for i in 200000 {
        let kind = i % 4;
        if kind == 0 {
            arrayMega.push(Shape { kind: 0, a: (i % 97) + 1, b: 0 });
        } else if kind == 1 {
            arrayMega.push(Shape { kind: 1, a: (i % 89) + 1, b: 0 });
        } else if kind == 2 {
            arrayMega.push(Shape { kind: 2, a: (i % 83) + 1, b: (i % 79) + 1 });
        } else {
            arrayMega.push(Shape { kind: 3, a: (i % 73) + 1, b: (i % 71) + 1 });
        }
    }

    for i in 200000 {
        let shape = arrayMega[i];
        total = (total * 31 + (area(shape) % 65521)) % 65521;
    }

    print(200000);
    print(total);
}
