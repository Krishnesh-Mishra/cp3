#ifndef PCM_H
#define PCM_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
unsigned pcm_gain(int *samples, size_t capacity, int gain, int offset);
#ifdef __cplusplus
}
#endif
#endif
