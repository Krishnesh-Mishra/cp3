#ifndef CP3_NATIVE_INSTALL_EXPRESSION_MACROS_H
#define CP3_NATIVE_INSTALL_EXPRESSION_MACROS_H

#ifdef __cplusplus
extern "C" {
#endif

#define FIXTURE_CLAMP(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))
#define FIXTURE_ABS(value) ((value) < 0 ? -(value) : (value))
#define FIXTURE_UNSUPPORTED(value) fixture_unbound_call(value)

#ifdef __cplusplus
}
#endif
#endif
