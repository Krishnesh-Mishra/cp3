#include "native_cases/layout.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int fixture_layout_read_packed(struct FixturePacked value) {
    return value.tag + value.value;
}

int fixture_layout_packed_offset(void) {
    return offsetof(struct FixturePacked, value);
}

unsigned int fixture_layout_read_bits(const struct FixtureBits *value) {
    return value->mode * 10U + value->flags;
}

struct FixturePacket *fixture_layout_make_packet(const unsigned char *data, size_t size) {
    if (size > SIZE_MAX - sizeof(struct FixturePacket)) {
        return NULL;
    }
    struct FixturePacket *packet = malloc(sizeof(*packet) + size);
    if (packet != NULL) {
        packet->size = size;
        if (size != 0) {
            memcpy(packet->bytes, data, size);
        }
    }
    return packet;
}

size_t fixture_layout_copy_packet(const struct FixturePacket *packet,
                                 unsigned char *dst, size_t capacity) {
    if (packet == NULL) {
        return 0;
    }
    const size_t count = capacity < packet->size ? capacity : packet->size;
    if (count != 0) {
        memcpy(dst, packet->bytes, count);
    }
    return count;
}

void fixture_layout_close_packet(struct FixturePacket *packet) {
    free(packet);
}

long double fixture_layout_extended(long double input) {
    return input * 2.0L + 0.125L;
}

long double fixture_layout_precise(void) { return 9007199254740993.0L; }
int fixture_layout_compare_extended(long double input) { return input == fixture_layout_precise(); }

struct FixtureWindow fixture_layout_window(void) {
    static unsigned char pixels[] = {65, 66, 67};
    struct FixtureWindow window = {{3, 4}, {16, 32, 64}, pixels, sizeof(pixels)};
    return window;
}

int fixture_layout_window_sum(const struct FixtureWindow *window) {
    return window->origin.x + window->samples[0] + window->pixels[0];
}

union FixtureRawValue fixture_layout_value(int integer) {
    union FixtureRawValue value = {.integer = integer};
    return value;
}

double fixture_layout_decimal(union FixtureRawValue value) { return value.decimal; }

static int operation_calls;
static int increment(int value) { return value + ++operation_calls; }
static void reset(void) { operation_calls = 0; }
static const char *describe(const char *text, const int *number) { return *number == 1 ? text : NULL; }
static enum FixtureAction action(enum FixtureAction value) { return value; }

const int *fixture_layout_readonly_number(void) {
    static const int number = 1;
    return &number;
}

const struct FixtureOperationTable *fixture_layout_operations(void) {
    static const struct FixtureOperationTable table = {increment, reset, describe, action};
    return &table;
}

FixtureOperation fixture_layout_operation(void) { return increment; }
FixtureOperation fixture_layout_no_operation(void) { return NULL; }

void fixture_layout_measure(int *out_low, int seed, double *out_high) {
    *out_low = seed - 1;
    *out_high = seed + 0.5;
}

int fixture_layout_describe(int status, int *out_count, unsigned long long *out_total) {
    if (status != 0) return status;
    *out_count = 4;
    *out_total = 9007199254740993ULL;
    return 0;
}
