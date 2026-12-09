// megamorphic-calls (cpp entry) -- mono vs megamorphic call sites. The mono
// phase fills an array of 200,000 Circles only behind the abstract Shape base
// and folds every area() through a Shape-typed variable; the mega phase
// refills the same fold with a mixed array of four shape kinds behind Shape.
//
// Build:  g++ -std=c++20 -O3 -o megamorphic-calls.exe main.cpp
// Run:    megamorphic-calls.exe
//
// Same workload and same output in every language entry (expected output in
// the task README).

#include <cstddef>
#include <iostream>
#include <memory>
#include <vector>

static const long long kCount = 200000;
static const long long kMod = 65521;

struct Shape {
    virtual ~Shape() = default;
    virtual long long area() const = 0;
};

struct Circle : Shape {
    long long radius;
    explicit Circle(long long r) : radius(r) {}
    long long area() const override { return radius * radius; }
};

struct Square : Shape {
    long long side;
    explicit Square(long long s) : side(s) {}
    long long area() const override { return side * side; }
};

struct Rect : Shape {
    long long width;
    long long height;
    Rect(long long w, long long h) : width(w), height(h) {}
    long long area() const override { return width * height; }
};

struct Triangle : Shape {
    long long base;
    long long height;
    Triangle(long long b, long long h) : base(b), height(h) {}
    long long area() const override { return (base * height) / 2; }
};

int main() {
    std::vector<std::unique_ptr<Shape>> arrayMono;
    arrayMono.reserve((std::size_t)kCount);
    for (long long i = 0; i < kCount; ++i) {
        arrayMono.push_back(std::make_unique<Circle>(i % 97 + 1));
    }

    long long total = 0;
    for (long long idx = 0; idx < kCount; ++idx) {
        Shape* shape = arrayMono[(std::size_t)idx].get();
        total = (total * 31 + (shape->area() % kMod)) % kMod;
    }

    std::vector<std::unique_ptr<Shape>> arrayMega;
    arrayMega.reserve((std::size_t)kCount);
    for (long long i = 0; i < kCount; ++i) {
        long long kind = i % 4;
        if (kind == 0) {
            arrayMega.push_back(std::make_unique<Circle>(i % 97 + 1));
        } else if (kind == 1) {
            arrayMega.push_back(std::make_unique<Square>(i % 89 + 1));
        } else if (kind == 2) {
            arrayMega.push_back(std::make_unique<Rect>(i % 83 + 1, i % 79 + 1));
        } else {
            arrayMega.push_back(std::make_unique<Triangle>(i % 73 + 1, i % 71 + 1));
        }
    }

    for (long long idx = 0; idx < kCount; ++idx) {
        Shape* shape = arrayMega[(std::size_t)idx].get();
        total = (total * 31 + (shape->area() % kMod)) % kMod;
    }

    std::cout << kCount << "\n" << total << "\n";
    return 0;
}
