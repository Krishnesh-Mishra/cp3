#include "native_cases/pointer_contracts.h"

#include <stdlib.h>

void fixture_pointer_image_open(FixtureImage **out) {
    FixtureImage *image = malloc(sizeof(*image));
    if (image == NULL) {
        *out = NULL;
        return;
    }
    image->size = 3;
    image->width = 3;
    image->height = 1;
    image->data = malloc(image->size);
    if (image->data == NULL) {
        free(image);
        *out = NULL;
        return;
    }
    image->data[0] = 'C';
    image->data[1] = 0;
    image->data[2] = 'B';
    *out = image;
}

void fixture_pointer_image_close(FixtureImage *image) {
    free(image->data);
    free(image);
}

int fixture_pointer_image_widths(FixtureImage *const *images, size_t count) {
    int result = 0;
    for (size_t i = 0; i < count; ++i) result += images[i]->width;
    return result;
}

const unsigned char *fixture_pointer_image_pixels(FixtureImage *image, size_t *length) {
    *length = image->size;
    return image->data;
}

const unsigned char *fixture_pointer_image_crop(const FixtureImage *image, size_t *length) {
    if (image->width <= 0 || image->height != 1 || (size_t)image->width > image->size) {
        *length = 0;
        return NULL;
    }
    *length = (size_t)image->width;
    return image->data;
}

const unsigned char *fixture_pointer_invalid_pixels(size_t *length) {
    *length = 3;
    return NULL;
}

void fixture_pointer_double(double start, double *out_value) {
    *out_value = start + 0.25;
}

int fixture_pointer_short(int status, short *out_value) {
    if (status == 0) *out_value = -17;
    return status;
}

static unsigned char *registered_buffer;
static size_t registered_length;

void fixture_pointer_register(unsigned char *data, size_t size) {
    registered_buffer = data;
    registered_length = size;
}

void fixture_pointer_unregister(unsigned char *data) {
    if (registered_buffer == data) {
        registered_buffer = NULL;
        registered_length = 0;
    }
}

int fixture_pointer_store(int offset, int byte) {
    if (offset < 0 || (size_t)offset >= registered_length) return 0;
    registered_buffer[offset] = (unsigned char)byte;
    return 1;
}

void fixture_pointer_scale_double(double *values, size_t count) {
    for (size_t i = 0; i < count; ++i) values[i] *= 2;
}

void fixture_pointer_increment_long(long long *values, unsigned char count) {
    for (unsigned char i = 0; i < count; ++i) ++values[i];
}

unsigned __int128 fixture_pointer_wide_unsigned(unsigned __int128 value) {
    return value + 1;
}

__int128 fixture_pointer_wide_signed(__int128 value) {
    return value - 1;
}

static int values[] = {1, 2, 3};

int *fixture_pointer_values(void) { return values; }

int *fixture_pointer_bounded(int *count) {
    *count = fixture_pointer_count();
    return values;
}

const int *fixture_pointer_readonly(int *count) {
    return fixture_pointer_bounded(count);
}

int *fixture_pointer_null(int *count) {
    *count = 0;
    return NULL;
}

int *fixture_pointer_negative(int *count) {
    *count = -1;
    return values;
}

int fixture_pointer_count(void) {
    return (int)(sizeof(values) / sizeof(values[0]));
}

int fixture_pointer_read_first(const int *data) { return data[0]; }

void *fixture_pointer_opaque_values(void) { return values; }
const void *fixture_pointer_const_values(void) { return values; }

int **fixture_pointer_cells(void) {
    static int *cells[] = {values, values + 1};
    return cells;
}

void fixture_pointer_swap_cells(int **cells) {
    int *first = cells[0];
    cells[0] = cells[1];
    cells[1] = first;
}

void fixture_pointer_increment_values(int *data, size_t count) {
    for (size_t i = 0; i < count; ++i) ++data[i];
}

void *fixture_pointer_unaligned(void) { return (unsigned char *)values + 1; }

int fixture_pointer_read_scalar(const int *value) { return value == NULL ? -1 : *value; }

int *fixture_pointer_square(int *value) {
    *value *= *value;
    return value;
}

int *fixture_pointer_choose(int *first, int *second) { return *first > *second ? first : second; }
