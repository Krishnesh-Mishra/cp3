#ifndef CP3_NATIVE_INSTALL_EXPRESSION_MACROS_H
#define CP3_NATIVE_INSTALL_EXPRESSION_MACROS_H

#ifdef __cplusplus
extern "C" {
#endif

#define FIXTURE_CLAMP(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))
#define FIXTURE_ABS(value) ((value) < 0 ? -(value) : (value))
#define FIXTURE_UNSUPPORTED(value) fixture_unbound_call(value)
#define FIXTURE_FLAGS(value, mask) (((value) & (mask)) << 1)
#define FIXTURE_LIMIT (9007199254740993ULL)
#define FIXTURE_VERSION "native 1"
#define FIXTURE_RATIO 1.25f
#define FIXTURE_TWICE(value) ((value) + (value))
#define FIXTURE_LOW_BYTE(value) ((value) & 0xffu)
#define FIXTURE_NEGATIVE (-7)
#define FIXTURE_LIMIT_ALIAS FIXTURE_LIMIT
int fixture_macro_increment(int value);
#define FIXTURE_FORWARD(value) fixture_macro_increment((value))
#define FIXTURE_INCREMENT_ALIAS fixture_macro_increment

#ifdef __cplusplus
}
#endif
#endif
