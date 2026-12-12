#include "native_cases/c_only.h"

#include <stdlib.h>
#include <string.h>

struct FixtureCOnly {
    int value;
};

int fixture_c_only_add(int class, int new) {
    return class + new;
}

size_t fixture_c_only_copy(unsigned char *template, size_t capacity) {
    const char message[] = "C!";
    const size_t count = capacity < sizeof(message) - 1 ? capacity : sizeof(message) - 1;
    if (count != 0) {
        memcpy(template, message, count);
    }
    return count;
}

struct FixtureCOnly *fixture_c_only_open(int value) {
    struct FixtureCOnly *handle = malloc(sizeof(*handle));
    if (handle != NULL) {
        handle->value = value;
    }
    return handle;
}

int fixture_c_only_read(const struct FixtureCOnly *handle) {
    return handle != NULL ? handle->value : -1;
}

void fixture_c_only_close(struct FixtureCOnly *handle) {
    free(handle);
}
