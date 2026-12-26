#include "native_cases/general_union.h"

enum FixtureValueKind fixture_read_value(int choice, union FixtureValue *out) {
    switch (choice) {
        case 0:
            out->small = -17;
            return FIXTURE_SMALL;
        case 1:
            out->wide = UINT64_C(9007199254740993);
            return FIXTURE_WIDE;
        case 2:
            out->fraction = 1.25f;
            return FIXTURE_FRACTION;
        case 3:
            out->flag = true;
            return FIXTURE_FLAG;
        default:
            return (enum FixtureValueKind)99;
    }
}
