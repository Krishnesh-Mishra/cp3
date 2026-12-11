/* =============================================================================
 * tests/cli/fixtures/native-sdk-c/include/demo/native_c.h
 *
 * Pure-C fixture for `native-install`: an enum, a plain struct, free
 * functions (one with a pointer+length byte buffer), and a parameter named
 * `class` - valid C, invalid C++ - so a binding only succeeds when the
 * header is parsed as C (`-x c`), not always as C++.
 * ============================================================================= */
#ifndef DEMO_NATIVE_C_H
#define DEMO_NATIVE_C_H

#include <stddef.h>

enum demo_color {
    DEMO_RED,
    DEMO_GREEN,
    DEMO_BLUE
};

struct demo_point {
    double x;
    double y;
};

int demo_add(int a, int b);
const char* demo_version(void);

/* `class` is an ordinary identifier in C; it is a keyword in C++. */
int demo_classify(int class, int value);

/* Buffer: a const byte pointer immediately followed by its length. */
int demo_checksum(const unsigned char* data, size_t length);

#endif
