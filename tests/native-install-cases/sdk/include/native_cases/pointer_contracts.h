#ifndef CP3_NATIVE_INSTALL_CASES_POINTER_CONTRACTS_H
#define CP3_NATIVE_INSTALL_CASES_POINTER_CONTRACTS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FixtureImage {
    unsigned char *data;
    size_t size;
    int width;
    int height;
} FixtureImage;

/** @cp3 handle_output_void */
void fixture_pointer_image_open(FixtureImage **out);
void fixture_pointer_image_close(FixtureImage *image);
int fixture_pointer_image_widths(FixtureImage *const *images, size_t count);

/** @cp3 copy_buffer */
const unsigned char *fixture_pointer_image_pixels(FixtureImage *image, size_t *length);

/**
 * @cp3 buffer_record
 * @cp3 copy_buffer
 */
const unsigned char *fixture_pointer_image_crop(const FixtureImage *image, size_t *length);

/** @cp3 copy_buffer */
const unsigned char *fixture_pointer_invalid_pixels(size_t *length);

void fixture_pointer_double(double start, double *out_value);

/** @cp3 scalar_output_zero_success */
int fixture_pointer_short(int status, short *out_value);

/** @cp3 retain_buffer sample */
void fixture_pointer_register(unsigned char *data, size_t size);

/** @cp3 release_buffer sample */
void fixture_pointer_unregister(unsigned char *data);

int fixture_pointer_store(int offset, int byte);

void fixture_pointer_scale_double(double *values, size_t count);
void fixture_pointer_increment_long(long long *values, unsigned char count);
unsigned __int128 fixture_pointer_wide_unsigned(unsigned __int128 value);
__int128 fixture_pointer_wide_signed(__int128 value);

int *fixture_pointer_values(void);
/** @cp3 pointer_length */
int *fixture_pointer_bounded(int *count);
/** @cp3 pointer_length */
const int *fixture_pointer_readonly(int *count);
/** @cp3 pointer_length */
int *fixture_pointer_null(int *count);
/** @cp3 pointer_length */
int *fixture_pointer_negative(int *count);
int fixture_pointer_count(void);
int fixture_pointer_read_first(const int *values);
void *fixture_pointer_opaque_values(void);
const void *fixture_pointer_const_values(void);
int **fixture_pointer_cells(void);
void fixture_pointer_swap_cells(int **cells);
void fixture_pointer_increment_values(int *values, size_t count);
void *fixture_pointer_unaligned(void);
int fixture_pointer_read_scalar(const int *value);
int *fixture_pointer_square(int *value);
int *fixture_pointer_choose(int *first, int *second);

#ifdef __cplusplus
}
#endif

#endif
