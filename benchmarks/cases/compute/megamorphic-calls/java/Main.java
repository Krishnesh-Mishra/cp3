// megamorphic-calls (java entry) -- mono vs megamorphic call sites. The mono
// phase fills an array of 200,000 Circles only behind the Shape interface and
// folds every area() through a Shape-typed variable; the mega phase refills
// the same fold with a mixed array of four shape kinds behind Shape.
//
// Same workload and same output as every other language entry (expected
// output in the task README).

public class Main {
    private static final int COUNT = 200_000;
    private static final long MOD = 65521;

    private interface Shape {
        long area();
    }

    private static final class Circle implements Shape {
        final long radius;

        Circle(long radius) {
            this.radius = radius;
        }

        @Override
        public long area() {
            return radius * radius;
        }
    }

    private static final class Square implements Shape {
        final long side;

        Square(long side) {
            this.side = side;
        }

        @Override
        public long area() {
            return side * side;
        }
    }

    private static final class Rect implements Shape {
        final long width;
        final long height;

        Rect(long width, long height) {
            this.width = width;
            this.height = height;
        }

        @Override
        public long area() {
            return width * height;
        }
    }

    private static final class Triangle implements Shape {
        final long base;
        final long height;

        Triangle(long base, long height) {
            this.base = base;
            this.height = height;
        }

        @Override
        public long area() {
            return (base * height) / 2;
        }
    }

    public static void main(String[] args) {
        Shape[] arrayMono = new Shape[COUNT];
        for (int i = 0; i < COUNT; i++) {
            arrayMono[i] = new Circle(i % 97 + 1);
        }

        long total = 0;
        for (int i = 0; i < COUNT; i++) {
            Shape shape = arrayMono[i];
            total = (total * 31 + (shape.area() % MOD)) % MOD;
        }

        Shape[] arrayMega = new Shape[COUNT];
        for (int i = 0; i < COUNT; i++) {
            int kind = i % 4;
            if (kind == 0) {
                arrayMega[i] = new Circle(i % 97 + 1);
            } else if (kind == 1) {
                arrayMega[i] = new Square(i % 89 + 1);
            } else if (kind == 2) {
                arrayMega[i] = new Rect(i % 83 + 1, i % 79 + 1);
            } else {
                arrayMega[i] = new Triangle(i % 73 + 1, i % 71 + 1);
            }
        }

        for (int i = 0; i < COUNT; i++) {
            Shape shape = arrayMega[i];
            total = (total * 31 + (shape.area() % MOD)) % MOD;
        }

        System.out.println(COUNT);
        System.out.println(total);
    }
}
