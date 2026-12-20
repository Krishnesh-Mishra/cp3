#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Point { int x; int y; };
int scalar(int i);
int label(int i, const char *text);
int names(int i, const char *const *items, size_t count);
int point(int i, const struct Point *value);
int write_byte(int i, unsigned char *data, size_t length);
const char *response(int i);
double now_ms(void);

#ifdef __cplusplus
}
#endif
