#ifndef CP3_NATIVE_INSTALL_CASES_CPP_VALUES_HPP
#define CP3_NATIVE_INSTALL_CASES_CPP_VALUES_HPP

#include <stdexcept>

namespace fixture {

inline int live_count = 0;

class Value {
public:
    explicit Value(int contents = 11) : contents_(contents) {
        ++live_count;
    }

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

    static Value twice(int contents = 9) { return Value(contents * 2); }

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
