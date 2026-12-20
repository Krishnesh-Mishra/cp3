#ifndef CP3_NATIVE_INSTALL_CASES_TEMPLATES_HPP
#define CP3_NATIVE_INSTALL_CASES_TEMPLATES_HPP

namespace fixture {

template<class T>
T add(T left, T right) {
    return left + right;
}

template<class T, class U>
T convert(U value) { return static_cast<T>(value); }

template<class T, class U>
bool compare(T left, U right) { return left == right; }

template<int Scale>
int scale(int value) { return value * Scale; }

template<class T, unsigned Count>
T multiply(T value) { return static_cast<T>(value * Count); }

}

#endif
