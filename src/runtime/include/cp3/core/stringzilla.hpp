#pragma once

#include <cstddef>

#if defined(CP3_STRING_STRINGZILLA)
// The Windows static archive exports the C ABI. The upstream dispatch header
// marks these functions dllexport, which is inappropriate for consumers.
extern "C" const char* sz_find(const char* haystack, std::size_t haystack_length,
                               const char* needle, std::size_t needle_length);
extern "C" const char* sz_rfind(const char* haystack, std::size_t haystack_length,
                                const char* needle, std::size_t needle_length);
extern "C" const char* sz_rfind_byte(const char* haystack, std::size_t haystack_length,
                                     const char* needle);
#endif
