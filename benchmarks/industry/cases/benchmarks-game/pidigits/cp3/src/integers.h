#ifndef CP3_CLBG_INTEGERS_H
#define CP3_CLBG_INTEGERS_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ClbgIntegerBank;
struct ClbgIntegerBank *clbg_integers_open(void);
void clbg_integers_close(struct ClbgIntegerBank *bank);
void clbg_integers_set(struct ClbgIntegerBank *bank, uint32_t reg, uint32_t value);
void clbg_integers_multiply(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t factor);
void clbg_integers_add(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t b);
void clbg_integers_subtract_product(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t factor);
int32_t clbg_integers_floor(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t divisor);

#ifdef __cplusplus
}
#endif
#endif
