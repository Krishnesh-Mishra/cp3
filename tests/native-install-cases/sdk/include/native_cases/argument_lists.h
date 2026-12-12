#ifndef CP3_NATIVE_INSTALL_CASES_ARGUMENT_LISTS_H
#define CP3_NATIVE_INSTALL_CASES_ARGUMENT_LISTS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int fixture_check_names(const char *const *names, size_t count);
int fixture_check_slots(void **args, void **extra);

#ifdef __cplusplus
}
#endif

#endif
