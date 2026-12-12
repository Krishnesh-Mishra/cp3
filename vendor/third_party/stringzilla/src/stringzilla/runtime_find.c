/**
 *  @file src/stringzilla/runtime_find.c
 *  @brief CP3-modified, find-only pruning of StringZilla's runtime dispatch TU.
 *  @author Ash Vardanian (upstream `c/stringzilla/runtime.c`, January 16, 2024)
 *
 *  MODIFICATION NOTICE (Apache-2.0 section 4(b)): this file was changed by CP3.
 *  It is a new translation unit derived from the vendored upstream
 *  `src/stringzilla/runtime.c` at StringZilla v5.3.2 (commit
 *  3cd0f9bcab97912dd36ca4ca4253f1f46b33ef8e); the vendored `runtime.c` itself
 *  is kept byte-for-byte and is NOT built. Changes from upstream: (1) the
 *  dispatch-table initializer calls ONLY `sz_dispatch_find_update_` (the
 *  find-domain updater defined in the vendored `find.c`, which fills the
 *  `find`/`rfind`/`find_byte`/`rfind_byte`/`find_byteset`/`rfind_byteset`
 *  slots) instead of all sixteen per-domain updaters, so the other fifteen
 *  domain TUs are never referenced and need not be linked; (2) the
 *  version/capabilities exports and the MSVC `.CRT$XCS`/`DllMain` init path
 *  from upstream `runtime.c` are omitted -- this TU targets the GCC/Clang
 *  constructor lane only. The table definition, the capability computation
 *  (`sz_capabilities_comptime_implementation_() &`
 *  `sz_capabilities_runtime_implementation_()`, identical to upstream
 *  `sz_capabilities()`), the public `sz_dispatch_table_init()` re-init entry,
 *  and the constructor mechanism are otherwise unchanged from upstream.
 *  This is the prune described in vendor/third_party/stringzilla/
 *  INTEGRATION.md section 4.3, promoted from the temporary TU that built
 *  the first windows-x64 archive; semantics are preserved exactly.
 */
#include "dispatch.h"                /* table struct; forces SZ_DYNAMIC_DISPATCH=1 */
#include <stringzilla/stringzilla.h> /* sz_capabilities_*_implementation_ inlines */

#if defined(_MSC_VER)
__declspec(align(64)) SZ_DISPATCH_INTERNAL sz_implementations_t sz_dispatch_table;
#else
__attribute__((aligned(64))) SZ_DISPATCH_INTERNAL sz_implementations_t sz_dispatch_table;
#endif

/* Same caps computation as vendored runtime.c's sz_capabilities(). */
static sz_capability_t sz_caps_find_only_(void) {
    return (sz_capability_t)(sz_capabilities_comptime_implementation_() &
                             sz_capabilities_runtime_implementation_());
}

static void sz_dispatch_init_find_only_(void) {
    sz_dispatch_find_update_(sz_caps_find_only_());
}

/* Public re-init entry, mirroring runtime.c's sz_dispatch_table_init. */
void sz_dispatch_table_init(void) { sz_dispatch_init_find_only_(); }

#if !defined(_MSC_VER)
__attribute__((constructor)) static void sz_dispatch_init_on_load_(void) {
    sz_dispatch_init_find_only_();
}
#endif
