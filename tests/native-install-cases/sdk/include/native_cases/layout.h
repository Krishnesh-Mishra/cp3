#ifndef CP3_NATIVE_INSTALL_CASES_LAYOUT_H
#define CP3_NATIVE_INSTALL_CASES_LAYOUT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 1)
struct FixturePacked {
    unsigned char tag;
    int value;
};
#pragma pack(pop)

struct FixtureBits {
    unsigned int mode : 3;
    unsigned int flags : 5;
};

int fixture_layout_read_packed(struct FixturePacked value);
int fixture_layout_packed_offset(void);
unsigned int fixture_layout_read_bits(const struct FixtureBits *value);

struct FixturePacket {
    size_t size;
    unsigned char bytes[];
};
struct FixturePacket *fixture_layout_make_packet(const unsigned char *data, size_t size);
size_t fixture_layout_copy_packet(const struct FixturePacket *packet,
                                 unsigned char *dst, size_t capacity);
void fixture_layout_close_packet(struct FixturePacket *packet);

long double fixture_layout_extended(long double input);
long double fixture_layout_precise(void);
int fixture_layout_compare_extended(long double input);

struct FixtureCoordinates { int x; int y; };
struct FixtureWindow {
    struct FixtureCoordinates origin;
    int samples[3];
    unsigned char *pixels;
    size_t size;
};

union FixtureRawValue { int integer; double decimal; };
struct FixtureWindow fixture_layout_window(void);
int fixture_layout_window_sum(const struct FixtureWindow *window);
union FixtureRawValue fixture_layout_value(int integer);
double fixture_layout_decimal(union FixtureRawValue value);

typedef int (*FixtureOperation)(int value);
enum FixtureAction { FIXTURE_ACTION_FIRST = 1, FIXTURE_ACTION_SECOND = 2 };
struct FixtureOperationTable {
    FixtureOperation increment;
    void (*reset)(void);
    const char *(*describe)(const char *text, const int *number);
    enum FixtureAction (*action)(enum FixtureAction value);
};
const struct FixtureOperationTable *fixture_layout_operations(void);
FixtureOperation fixture_layout_operation(void);
FixtureOperation fixture_layout_no_operation(void);
const int *fixture_layout_readonly_number(void);

void fixture_layout_measure(int *out_low, int seed, double *out_high);
/** @cp3 scalar_output_zero_success */
int fixture_layout_describe(int status, int *out_count, unsigned long long *out_total);

#ifdef __cplusplus
}
#endif

#endif
