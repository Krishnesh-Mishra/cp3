#include "native_cases/native_types.h"
#include <string.h>

static int device_value = 84;
enum DeviceStatus device_allocate(void **devPtr, size_t size) {
    if (size == 0) return DeviceFailure;
    *devPtr = &device_value;
    return DeviceSuccess;
}
int device_read(void *handle) {
    return handle ? *(int *)handle : -1;
}
int device_name(int index, const char **name) {
    if (index != 0) return -1;
    *name = "device";
    return 0;
}
int device_status_code(const enum DeviceStatus *status) { return *status; }
void write_bytes(unsigned char data[4]) { memcpy(data, "abcd", 4); }
int read_values(const int values[], size_t count) {
    int sum = 0;
    for (size_t i = 0; i < count; ++i) sum += values[i];
    return sum;
}
void swap_values(int values[2]) {
    int first = values[0];
    values[0] = values[1];
    values[1] = first;
}
const wchar_t *wide_echo(const wchar_t *input) { return input; }
int sum_samples(const Sample items[], size_t count) {
    int sum = 0;
    for (size_t i = 0; i < count; ++i) sum += items[i].x + items[i].y;
    return sum;
}
void adjust_samples(Sample items[2]) {
    items[0].x += 10;
    items[1].y += 20;
}
NamedValue make_named(int number) { return (NamedValue){"key", NULL, number}; }
void set_named(NamedValue items[1]) { items[0].number += 21; }
int read_named(const NamedValue items[1]) {
    return strcmp(items[0].key, "key") == 0 ? items[0].number : -1;
}
int label_count(const char *const labels[2]) {
    return (int)(strlen(labels[0]) + strlen(labels[1]));
}
int last_label(const char *const labels[], size_t count) {
    return (int)strlen(labels[count - 1]);
}
Sample *sample_handle(void) {
    static Sample sample = { 5, 6 };
    return &sample;
}
int sample_handles(Sample *const handles[2]) { return handles[0]->x + handles[1]->y; }
void replace_sample(Sample *items[2]) {
    static Sample replacement = { 31, 37 };
    items[1] = &replacement;
}
int sample_x(const Sample *sample) { return sample->x; }
static int times_two(int x) { return 2 * x; }
static int times_three(int x) { return 3 * x; }
Apply *operation_slot(void) {
    static Apply operation = times_two;
    return &operation;
}
void replace_operation(Apply *slot) { if (slot) *slot = times_three; }
void get_op(int (**op)(int)) { *op = times_two; }
int query_op(int id, Apply *op, bool *available, const char **label) {
    if (id != 1) return -1;
    *op = times_three;
    *available = true;
    *label = "triple";
    return 0;
}
static int run_op(Apply fn, int x) { return fn(x); }
UseApply get_runner(void) { return run_op; }
int pass_operation(UseApply visitor) { return visitor(times_two, 7); }
const char **text_slot(void) {
    static const char *text;
    return &text;
}
int set_text(const char **slot) {
    if (!slot) return -1;
    *slot = "new text";
    return 0;
}
bool *flag_slot(void) {
    static bool flag = false;
    return &flag;
}
bool test_flag(const bool *flag) { return flag && *flag; }
static int calls;
const char *text_result(const char *text) {
    ++calls;
    return text[0] ? text : NULL;
}
int text_calls(void) { return calls; }
int status_count(const enum DeviceStatus items[], size_t count) {
    int failures = 0;
    for (size_t i = 0; i < count; ++i) failures += items[i] == DeviceFailure;
    return failures;
}
const wchar_t *wide_null(void) { return NULL; }
const char *const *get_labels(void) {
    static const char *const labels[] = { "one", "two", NULL };
    return labels;
}
int check_labels(const char *const *items) { return strcmp(items[1], "two"); }
int write_number(FILE *file, int value) { return fprintf(file, "%d", value); }
int take_file(FILE *file) { return fclose(file); }
