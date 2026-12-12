#include "native_cases/argument_lists.h"

#include <stdint.h>
#include <string.h>

int fixture_check_names(const char *const *names, size_t count) {
    if (count == 0) {
        return 90;
    }
    if (count != 3 || names == NULL ||
        names[0] == NULL || names[1] == NULL || names[2] == NULL) {
        return -1;
    }
    if (strcmp(names[0], "red") == 0 &&
        strcmp(names[1], "") == 0 &&
        strcmp(names[2], "green\nblue") == 0) {
        return 93;
    }
    return -2;
}

int fixture_check_slots(void **args, void **extra) {
    if (extra != NULL || args == NULL ||
        args[0] == NULL || args[1] == NULL || args[2] == NULL) {
        return -1;
    }

    uint64_t device_address;
    int32_t count;
    float scale;
    memcpy(&device_address, args[0], sizeof device_address);
    memcpy(&count, args[1], sizeof count);
    memcpy(&scale, args[2], sizeof scale);
    return device_address == UINT64_C(9007199254740993) && count == -128 && scale == 0.5f;
}
