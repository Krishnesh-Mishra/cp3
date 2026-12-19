#include "stdout.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#endif

int pbm_binary_stdout(void) {
#ifdef _WIN32
    return _setmode(_fileno(stdout), _O_BINARY);
#else
    return 0;
#endif
}
