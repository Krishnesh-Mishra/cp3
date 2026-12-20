#include "bridge.h"

int scalar(int i) { return (i * 17 + 3) & 255; }
int label(int i, const char *text) { return text[i & 31]; }
int names(int i, const char *const *items, size_t count) {
    return count == 4 ? items[i & 3][0] : -1;
}
int point(int i, const struct Point *value) { return (i & 1) ? value->x : value->y; }

int write_byte(int i, unsigned char *data, size_t length) {
    if (length != 32) return -1;
    int index = i & 31;
    data[index] += 1;
    return data[index];
}

const char *response(int i) {
    return (i & 1) ? "short" : "abcdefghijklmnopqrstuvwxyz0123456789";
}

#ifdef _WIN32
#include <windows.h>
double now_ms(void) {
    LARGE_INTEGER tick, frequency;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&tick);
    return (double)tick.QuadPart * 1000.0 / (double)frequency.QuadPart;
}
#else
#include <time.h>
double now_ms(void) {
    struct timespec tick;
    clock_gettime(CLOCK_MONOTONIC, &tick);
    return (double)tick.tv_sec * 1000.0 + (double)tick.tv_nsec / 1000000.0;
}
#endif
