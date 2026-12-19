#include "native_cases/extensions.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int fixture_ext_format(char *dst, size_t capacity, const char *format, ...) {
    va_list args;
    va_start(args, format);
    const int result = vsnprintf(dst, capacity, format, args);
    va_end(args);
    return result;
}

int fixture_ext_promoted(int seed, ...) {
    va_list args;
    va_start(args, seed);
    const int small = va_arg(args, int);
    const double fraction = va_arg(args, double);
    va_end(args);
    return seed + small + (int)(2.0 * fraction);
}

static int opaque_value;
static int opaque_live;

void *fixture_ext_opaque_open(int value) {
    if (value < 0 || opaque_live) return NULL;
    opaque_value = value;
    opaque_live = 1;
    return &opaque_value;
}

int fixture_ext_opaque_run(void *handle, int multiplier) {
    if (!opaque_live || handle != &opaque_value) return -1;
    return *(int *)handle * multiplier;
}

void fixture_ext_opaque_close(void *handle) {
    if (handle == &opaque_value) opaque_live = 0;
}

int fixture_ext_opaque_live(void) { return opaque_live; }

size_t fixture_ext_fill_memory(void *dst, size_t capacity) {
    unsigned char *bytes = dst;
    for (size_t i = 0; i < capacity; ++i) bytes[i] = (unsigned char)('a' + i % 26);
    return capacity;
}

struct FixtureDatabase {
    int value;
};

static struct FixtureDatabase database = { 91 };
static int database_live;

int fixture_ext_open_db(const char *path, struct FixtureDatabase **out) {
    if (out == NULL) return 1;
    if (database_live || strcmp(path, "fixture.db") != 0) {
        *out = NULL;
        return 2;
    }
    *out = &database;
    database_live = 1;
    return 0;
}

int fixture_ext_db_value(const struct FixtureDatabase *db) {
    return database_live && db == &database ? db->value : -1;
}

void fixture_ext_close_db(struct FixtureDatabase *db) {
    if (db == &database) database_live = 0;
}

int fixture_ext_db_live(void) { return database_live; }

size_t fixture_ext_samples(int *dst, size_t capacity) {
    for (size_t i = 0; i < capacity; ++i) dst[i] = 10 + (int)(i % 20);
    return capacity;
}

int fixture_ext_sample_partial(int *dst, size_t capacity) {
    if (capacity == 0) return dst == NULL ? 0 : -1;
    if (capacity != 3 || dst[0] != (-2147483647 - 1) || dst[1] != 77 ||
        dst[2] != 2147483647) return -1;
    dst[1] = 314;
    return 1;
}
