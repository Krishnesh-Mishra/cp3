# =============================================================================
# src/CMakeLists.txt - module wiring for the cp3c compiler.
#
# Layout rule (STYLE.md §3): every module owns its own build file -
# `src/<module>/CMakeLists.txt` declares that module's target, source list,
# include directories and links. Adding a `.cpp` to a module means editing ONLY
# that module's CMakeLists.txt: never this file, never the repository root.
#
# This file does two things:
#   1. `add_subdirectory`s each module in *dependency order* (a module may only
#      link a module that has already been added).
#   2. Defines the `cp3c` executable from `src/main.cpp`.
#
# Dependency edges (do not introduce cycles):
#   cp3c -> cp3_cli -> { common, lexer, parser, modules, sema, codegen }
#                       cp3_parser  -> cp3_lexer -> cp3_common
#                       cp3_modules -> cp3_parser  (prelude/import resolution)
#                       cp3_sema    -> cp3_parser
#                       cp3_codegen -> cp3_sema
#                       cp3_runtime -> cp3_common   (not yet linked into cp3c)
# =============================================================================

add_subdirectory(common)   # frozen interfaces - links nothing
add_subdirectory(lexer)    # -> cp3_common
add_subdirectory(parser)   # -> cp3_lexer  (-> cp3_common)
add_subdirectory(modules)  # -> cp3_parser (prelude injection, import resolution)
add_subdirectory(sema)     # -> cp3_parser (-> cp3_lexer -> cp3_common)
add_subdirectory(codegen)  # -> cp3_sema
add_subdirectory(runtime)  # -> cp3_common (kept out of cp3c for now)
add_subdirectory(cli)      # -> common, lexer, parser, modules, sema, codegen

# -----------------------------------------------------------------------------
# cp3c executable
# Trivial by design: all behavior lives in cp3::runCli (src/cli/).
# -----------------------------------------------------------------------------
add_executable(cp3c "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
target_link_libraries(cp3c PRIVATE cp3_cli)
if(MINGW)
    enable_language(RC)
    target_sources(cp3c PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/cp3c.rc")
elseif(MSVC)
    target_link_options(cp3c PRIVATE "/MANIFEST:EMBED" "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/cp3c.manifest")
endif()
if(MINGW OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../vendor/third_party/mimalloc"
                     "${CMAKE_CURRENT_BINARY_DIR}/mimalloc")
    target_link_libraries(cp3c PRIVATE cp3_mimalloc)
    if(MINGW)
        # C++ allocations must use the same operators in the standard library
        # and in cp3c. Windows DLLs cannot interpose the executable's operators.
        target_link_options(cp3c PRIVATE -static)
    endif()
endif()
cp3_set_warnings(cp3c)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT MSVC)
    # Release, link-only (mirrors the user-program link in toolchain.cpp):
    # bind references to cp3c's own functions locally; no interposition.
    target_link_options(cp3c PRIVATE $<$<CONFIG:Release>:-Wl,-Bsymbolic-functions>)
endif()
if(CP3_SANITIZERS AND NOT MSVC)
    target_link_options(cp3c PRIVATE $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
endif()
