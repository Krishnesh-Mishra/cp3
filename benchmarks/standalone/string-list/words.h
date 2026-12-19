#ifndef WORDS_H
#define WORDS_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
unsigned words_hash(const char *const *words, size_t count);
#ifdef __cplusplus
}
#endif
#endif
