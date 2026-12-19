#ifndef CP3_NATIVE_INSTALL_CASES_GUARDED_H
#define CP3_NATIVE_INSTALL_CASES_GUARDED_H

#include <stddef.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum FixtureColor { FIXTURE_RED = 3, FIXTURE_GREEN = 7 };

int fixture_sum(int left, int right);
long long fixture_wide_number(void);
bool fixture_is_even(int value);
const char *fixture_echo(const char *value);
const char *fixture_missing_text(void);
enum FixtureColor fixture_current_color(void);
int fixture_color_code(enum FixtureColor value);

struct FixturePoint { double x; double y; };

struct FixturePoint fixture_shift(struct FixturePoint point, double x, double y);
void fixture_move(struct FixturePoint *point, double x, double y);
double fixture_point_x(const struct FixturePoint *point);
void fixture_count(int *out_count);

struct FixtureHandle;

struct FixtureHandle *fixture_open(int value);
int fixture_handle_value(const struct FixtureHandle *handle);
void fixture_close(struct FixtureHandle *handle);
int fixture_live_handles(void);

size_t fixture_fill_bytes(unsigned char *data, size_t capacity);
size_t fixture_fill_text(char *data, size_t capacity);
size_t fixture_fill_small(unsigned char *data, unsigned char capacity);
int fixture_checksum(const unsigned char *data, size_t length);

/** @cp3 synchronous_callback */
int fixture_apply(int value, int (*callback)(int));
/** @cp3 synchronous_callback */
int fixture_apply_pair(int value, int (*first)(int), int (*second)(int));
/** @cp3 synchronous_callback */
int fixture_message(int (*callback)(const char *, const int *));
int fixture_completed_callbacks(void);

union FixtureNumber { int i32; double f64; };
enum FixtureNumberKind { FIXTURE_I32 = 1, FIXTURE_F64 = 4 };

/** @cp3 tagged_union */
enum FixtureNumberKind fixture_number(int choice, union FixtureNumber *out);

extern int debug_level;
extern const int published_limit;
int fixture_read_debug(void);

#ifdef __cplusplus
}
#endif

#define ADD(left, right) ((left) + (right))

#endif
