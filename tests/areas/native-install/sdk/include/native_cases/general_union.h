#ifndef CP3_NATIVE_INSTALL_GENERAL_UNION_H
#define CP3_NATIVE_INSTALL_GENERAL_UNION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

union FixtureValue {
    int16_t small;
    uint64_t wide;
    float fraction;
    bool flag;
};

enum FixtureValueKind { FIXTURE_SMALL, FIXTURE_WIDE, FIXTURE_FRACTION, FIXTURE_FLAG };

/** @cp3 tagged_union */
enum FixtureValueKind fixture_read_value(int choice, union FixtureValue *out);

#ifdef __cplusplus
}
#endif
#endif
