#ifndef CP3_NATIVE_INSTALL_CASES_EXTENSIONS_H
#define CP3_NATIVE_INSTALL_CASES_EXTENSIONS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int fixture_ext_format(char *dst, size_t capacity, const char *format, ...);
int fixture_ext_promoted(int seed, ...);

void *fixture_ext_opaque_open(int value);
int fixture_ext_opaque_run(void *handle, int multiplier);
void fixture_ext_opaque_close(void *handle);
int fixture_ext_opaque_live(void);

/** @cp3 byte_buffer */
size_t fixture_ext_fill_memory(void *dst, size_t capacity);

struct FixtureDatabase;

/** @cp3 handle_output_zero_success */
int fixture_ext_open_db(const char *path, struct FixtureDatabase **out);
int fixture_ext_db_value(const struct FixtureDatabase *db);
void fixture_ext_close_db(struct FixtureDatabase *db);
int fixture_ext_db_live(void);

size_t fixture_ext_samples(int *dst, size_t capacity);
int fixture_ext_sample_partial(int *dst, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
