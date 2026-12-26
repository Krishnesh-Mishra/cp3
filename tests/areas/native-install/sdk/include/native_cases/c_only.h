#ifndef CP3_NATIVE_INSTALL_CASES_C_ONLY_H
#define CP3_NATIVE_INSTALL_CASES_C_ONLY_H

#include <stddef.h>

/* These are valid C parameter names and invalid C++ parameter names. */
int fixture_c_only_add(int class, int new);
size_t fixture_c_only_copy(unsigned char *template, size_t capacity);

struct FixtureCOnly;
struct FixtureCOnly *fixture_c_only_open(int value);
int fixture_c_only_read(const struct FixtureCOnly *handle);
void fixture_c_only_close(struct FixtureCOnly *handle);

#endif
