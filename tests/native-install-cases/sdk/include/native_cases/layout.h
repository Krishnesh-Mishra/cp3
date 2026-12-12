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

/* The flexible array is private to C. A portable SDK presents copy and
 * lifetime operations on the allocation instead of exposing the layout. */
struct FixturePacket;
struct FixturePacket *fixture_layout_make_packet(const unsigned char *data, size_t size);
size_t fixture_layout_copy_packet(const struct FixturePacket *packet,
                                 unsigned char *dst, size_t capacity);
void fixture_layout_close_packet(struct FixturePacket *packet);

long double fixture_layout_extended(long double input);

#ifdef __cplusplus
}
#endif

#endif
