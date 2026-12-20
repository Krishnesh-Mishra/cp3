#pragma once
#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum DeviceStatus { DeviceSuccess = 0, DeviceFailure = 1 };
enum DeviceStatus device_allocate(void **devPtr, size_t size);
int device_read(void *handle);
/** @cp3 handle_output_status name */
int device_name(int index, const char **name);
int device_status_code(const enum DeviceStatus *status);
void write_bytes(unsigned char data[4]);
int read_values(const int values[], size_t count);
void swap_values(int values[2]);
typedef struct Sample { int x; int y; } Sample;
int sum_samples(const Sample items[], size_t count);
void adjust_samples(Sample items[2]);
typedef struct NamedValue { const char *key; void *payload; int number; } NamedValue;
NamedValue make_named(int number);
void set_named(NamedValue items[1]);
int read_named(const NamedValue items[1]);
int label_count(const char *const labels[2]);
int last_label(const char *const labels[], size_t count);
int sample_handles(Sample *const handles[2]);
Sample *sample_handle(void);
int status_count(const enum DeviceStatus items[], size_t count);
void replace_sample(Sample *items[2]);
int sample_x(const Sample *sample);

typedef int (*Apply)(int);
typedef int (*UseApply)(Apply, int);
Apply *operation_slot(void);
void replace_operation(Apply *slot);
void get_op(int (**op)(int));
int query_op(int id, Apply *op, bool *available, const char **label);
UseApply get_runner(void);
/** @cp3 synchronous_callback */
int pass_operation(UseApply visitor);
const char **text_slot(void);
int set_text(const char **slot);
bool *flag_slot(void);
bool test_flag(const bool *flag);
const char *text_result(const char *text);
int text_calls(void);
const wchar_t *wide_echo(const wchar_t *input);
const wchar_t *wide_null(void);
const char *const *get_labels(void);
int check_labels(const char *const *items);
int write_number(FILE *file, int value);
/** @cp3 consume_file */
int take_file(FILE *file);

#ifdef __cplusplus
}
#endif
