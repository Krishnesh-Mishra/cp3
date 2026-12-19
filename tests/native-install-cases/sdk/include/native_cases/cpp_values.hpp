#ifndef CP3_NATIVE_INSTALL_CASES_CPP_VALUES_HPP
#define CP3_NATIVE_INSTALL_CASES_CPP_VALUES_HPP

#include <stdexcept>
#include <array>
#include <vector>
#include <memory>

namespace fixture {

inline int live_count = 0;

class Value {
public:
    explicit Value(int contents = 11) : contents_(contents) {
        ++live_count;
    }
    explicit Value(double contents) : Value(static_cast<int>(contents * 10)) {}

    Value(const Value&) = delete;

    ~Value() {
        --live_count;
    }

    int read() const {
        return contents_;
    }

    void write(int contents) {
        contents_ = contents;
    }

    int increment(int amount = 2) { return contents_ += amount; }
    int increment(double amount) { return contents_ += static_cast<int>(amount * 10); }

    static Value twice(int contents = 9) { return Value(contents * 2); }
    static Value twice(double contents) { return Value(contents * 2.0); }

private:
    int contents_;
};

inline Value make_value(int contents) {
    return Value(contents);
}

inline int live_values() {
    return live_count;
}

inline int add_with_default(int left, int right = 17) { return left + right; }
inline int choose(int value) { return value + 10; }
inline double choose(double value) { return value * 2.0; }
inline int ambiguous(short value) { return value; }
inline int ambiguous(unsigned short value) { return value; }
inline std::vector<int> numbers(int first) { return {first, first + 1}; }
inline int vector_sum(const std::vector<int>& values) {
    int sum = 0;
    for (int value : values) sum += value;
    return sum;
}
inline std::array<double, 2> pair_values() { return {1.25, 2.5}; }
inline double pair_sum(std::array<double, 2> values) { return values[0] + values[1]; }

inline std::shared_ptr<Value> shared_value(int value) { return std::make_shared<Value>(value); }
inline std::unique_ptr<Value> unique_value(int value) { return std::make_unique<Value>(value); }
inline std::shared_ptr<Value> retained;
inline void retain_value(const std::shared_ptr<Value>& value) { retained = value; }
inline void release_value() { retained.reset(); }
inline Value* borrow_value(Value& value) { return &value; }
inline Value& reference_value(Value& value) { return value; }
inline const Value& readonly_value(const Value& value) { return value; }
inline int pointer_value(const Value* value) { return value->read(); }
inline Value* null_value() { return nullptr; }

class LeftBase { protected: int left_ = 3; };
class RightBase { protected: int right_ = 5; };
class Combined : public LeftBase, public RightBase {
public:
    explicit Combined(int additional) : additional_(additional) {}
    int total() const { return left_ + right_ + additional_; }
private:
    int additional_;
};

inline int read_value(const Value& value) {
    return value.read();
}

class Input {
public:
    Input(const Value& value) : value_(&value) {}

    int read() const {
        return value_->read();
    }

private:
    const Value* value_;
};

inline int read_input(const Input& input) {
    return input.read();
}

inline int may_fail(int input) {
    if (input < 0) {
        throw std::runtime_error("fixture rejected the input");
    }
    return input;
}

}

#endif
