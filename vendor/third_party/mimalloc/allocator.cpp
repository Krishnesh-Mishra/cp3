// Use upstream's single translation unit so that extracting this object from
// a static archive also brings in the allocator's C and C++ entry points.
#if defined(__linux__)
#  define MI_MALLOC_OVERRIDE 1
#  define MI_NO_OVERRIDE_CXX 1
#endif
#define MI_STATIC_LIB 1

#include "src/static.c"
#include "mimalloc-new-delete.h"
