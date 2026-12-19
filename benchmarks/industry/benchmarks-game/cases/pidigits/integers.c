#include "integers.h"

#include <gmp.h>
#include <stdlib.h>

/* The benchmark uses five arbitrary-precision registers. No spigot or
   formatting logic crosses this boundary. */
struct ClbgIntegerBank {
    mpz_t reg[5];
};

struct ClbgIntegerBank *clbg_integers_open(void) {
    struct ClbgIntegerBank *bank = malloc(sizeof *bank);
    if (bank != NULL) {
        for (unsigned i = 0; i < 5; ++i) mpz_init(bank->reg[i]);
    }
    return bank;
}

void clbg_integers_close(struct ClbgIntegerBank *bank) {
    for (unsigned i = 0; i < 5; ++i) mpz_clear(bank->reg[i]);
    free(bank);
}

void clbg_integers_set(struct ClbgIntegerBank *bank, uint32_t reg, uint32_t value) {
    mpz_set_ui(bank->reg[reg], value);
}

void clbg_integers_multiply(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t factor) {
    mpz_mul_ui(bank->reg[out], bank->reg[a], factor);
}

void clbg_integers_add(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t b) {
    mpz_add(bank->reg[out], bank->reg[a], bank->reg[b]);
}

void clbg_integers_subtract_product(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t factor) {
    mpz_submul_ui(bank->reg[out], bank->reg[a], factor);
}

int32_t clbg_integers_floor(struct ClbgIntegerBank *bank, uint32_t out, uint32_t a, uint32_t divisor) {
    mpz_fdiv_q(bank->reg[out], bank->reg[a], bank->reg[divisor]);
    if (!mpz_fits_sint_p(bank->reg[out])) return INT32_MIN;
    return (int32_t)mpz_get_si(bank->reg[out]);
}
