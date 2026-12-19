#include "pcm.h"
#include <limits.h>
_Static_assert(INT_MIN == (-2147483647 - 1) && INT_MAX == 2147483647, "32-bit int required");
unsigned pcm_gain(int *samples, size_t count, int gain, int offset) {
    unsigned clipped = 0;
    for (size_t i = 0; i < count; ++i) {
        long long x = ((long long)samples[i] * gain + offset) / 256;
        if (x < -32768) { x = -32768; ++clipped; }
        if (x > 32767) { x = 32767; ++clipped; }
        samples[i] = (int)x;
    }
    return clipped;
}
