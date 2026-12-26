#include "native_cases/guarded.h"

int fixture_sum(int left, int right) { return left + right; }
long long fixture_wide_number(void) { return 9007199254740993LL; }
bool fixture_is_even(int value) { return value % 2 == 0; }
const char *fixture_echo(const char *value) { return value; }
const char *fixture_missing_text(void) { return NULL; }
enum FixtureColor fixture_current_color(void) { return FIXTURE_GREEN; }
int fixture_color_code(enum FixtureColor value) { return (int)value; }

struct FixturePoint fixture_shift(struct FixturePoint point, double x, double y) {
    fixture_move(&point, x, y);
    return point;
}

void fixture_move(struct FixturePoint *point, double x, double y) {
    point->x += x;
    point->y += y;
}

double fixture_point_x(const struct FixturePoint *point) { return point->x; }
void fixture_count(int *out_count) { *out_count = 42; }

struct FixtureHandle {
    int value;
};

/* One fixture slot suffices to verify explicit close without a CRT allocation. */
static struct FixtureHandle slot;
static int handle_open;

struct FixtureHandle *fixture_open(int value) {
    if (value < 0 || handle_open) return NULL;
    slot.value = value;
    handle_open = 1;
    return &slot;
}

int fixture_handle_value(const struct FixtureHandle *handle) { return handle->value; }

void fixture_close(struct FixtureHandle *handle) {
    if (handle == &slot) handle_open = 0;
}

int fixture_live_handles(void) { return handle_open; }

size_t fixture_fill_bytes(unsigned char *data, size_t capacity) {
    for (size_t i = 0; i < capacity; ++i) data[i] = (unsigned char)('A' + i % 26);
    return capacity;
}

size_t fixture_fill_text(char *data, size_t capacity) {
    if (capacity < 3) return 0;
    data[0] = 'O';
    data[1] = 'K';
    data[2] = '\0';
    return 2;
}

size_t fixture_fill_small(unsigned char *data, unsigned char capacity) {
    return fixture_fill_bytes(data, capacity);
}

int fixture_checksum(const unsigned char *data, size_t length) {
    int sum = 0;
    for (size_t i = 0; i < length; ++i) sum += data[i];
    return sum;
}

static int completed_callbacks;

int fixture_apply_pair(int value, int (*first)(int), int (*second)(int)) {
    return first(value) + second(value);
}

int fixture_message(int (*callback)(const char *, const int *)) {
    const int values[] = {4, 8};
    return callback("hello", values) + callback(NULL, values);
}

int fixture_apply(int value, int (*callback)(int)) {
    const int result = callback(value);
    ++completed_callbacks;
    return result;
}

int fixture_completed_callbacks(void) { return completed_callbacks; }

enum FixtureNumberKind fixture_number(int choice, union FixtureNumber *out) {
    if (choice == 0) {
        out->i32 = -17;
        return FIXTURE_I32;
    }
    if (choice == 1) {
        out->f64 = 2.5;
        return FIXTURE_F64;
    }
    return (enum FixtureNumberKind)3;
}

int debug_level = 1;
const int published_limit = 19;

int fixture_read_debug(void) { return debug_level; }
