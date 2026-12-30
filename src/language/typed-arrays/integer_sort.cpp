// Keep third-party SIMD macros and intrinsics private to this translation unit.
#include "cp3/integer_sort.hpp"

#if defined(CP3_INTEGER_SORT_AVAILABLE)
#include "cp3/third_party/x86-simd-sort/x86simdsort-static-incl.h"

namespace cp3::runtime::detail {
template <class E>
void sortWideIntegers(E* data, std::size_t size, bool descending) {
    x86simdsortStatic::qsort(data, size, false, descending);
}

template void sortWideIntegers(std::int32_t*, std::size_t, bool);
template void sortWideIntegers(std::uint32_t*, std::size_t, bool);
template void sortWideIntegers(std::int64_t*, std::size_t, bool);
template void sortWideIntegers(std::uint64_t*, std::size_t, bool);
}  // namespace cp3::runtime::detail
#endif
