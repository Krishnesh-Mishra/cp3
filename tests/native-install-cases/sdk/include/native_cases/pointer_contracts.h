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

#ifdef __cplusplus
}
#endif

#endif
