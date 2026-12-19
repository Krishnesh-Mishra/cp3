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

#ifdef __cplusplus
}
#endif
#endif
