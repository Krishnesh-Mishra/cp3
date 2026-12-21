# =============================================================================
# cp3_cli - command surface (init/run/check/dev/build/fmt/clean/exec/version).
#
# OWNERSHIP: CLI/pipeline owner. All rendering of diagnostics happens here, and
# the exit-code contract (ARCHITECTURE.md §4) lives here.
#
# ADDING A SOURCE FILE: append one line to `cp3_cli_sources` below. The units
# live under `src/{commands,pkg,archive,toolchain}/`; private headers live in
# `src/detail/` (STYLE.md §8) - headers declare, `.cpp` defines.
# =============================================================================

set(cp3_cli_sources
    src/cli.cpp
    src/commands/docs/docs.cpp
    src/toolchain/runtime/util.cpp
    src/toolchain/runtime/process.cpp
    src/toolchain/runtime/worker_module.cpp
    src/toolchain/runtime/worker_sites.cpp
    src/pkg/cache/cache.cpp
    src/detail/native/native_packages.cpp
    src/toolchain/toolchain/toolchain.cpp
    src/toolchain/probe/toolchain_probe.cpp
    src/toolchain/probe/toolchain_target.cpp
    src/toolchain/probe/toolchain_versions.cpp
    src/toolchain/toolchain/toolchain_available.cpp
    src/toolchain/toolchain/toolchain_config.cpp
    src/toolchain/toolchain/toolchain_manifest.cpp
    src/toolchain/probe/toolchain_select.cpp
    src/toolchain/toolchain/toolchain_menu.cpp
    src/toolchain/probe/toolchain_wizard.cpp
    src/toolchain/toolchain/toolchain_install.cpp
    src/toolchain/runtime/diagnostics.cpp
    src/toolchain/runtime/interface_hash.cpp
    src/toolchain/runtime/incremental.cpp
    src/toolchain/runtime/pipeline.cpp
    src/commands/run/common.cpp
    src/commands/run/arguments.cpp
    src/commands/build/check.cpp
    src/commands/lsp/lsp.cpp
    src/commands/lsp/lsp_intel.cpp
    src/commands/lsp/lsp_intel_docs.cpp
    src/commands/lsp/intel/lsp_intel_query.cpp
    src/commands/lsp/lsp_intel_define.cpp
    src/commands/lsp/lsp_intel_complete.cpp
    src/commands/lsp/intel/lsp_intel_references.cpp
    src/commands/lsp/intel/lsp_intel_hierarchy.cpp
    src/commands/lsp/intel/lsp_intel_calls.cpp
    src/commands/lsp/intel/lsp_intel_members.cpp
    src/commands/lsp/intel/lsp_intel_names.cpp
    src/commands/lsp/intel/lsp_intel_position.cpp
    src/commands/lsp/intel/lsp_intel_scope.cpp
    src/commands/lsp/intel/lsp_intel_walk.cpp
    src/commands/lsp/intel/lsp_intel_walk_children.cpp
    src/commands/run/dap.cpp
    src/commands/run/run.cpp
    src/commands/build/build.cpp
    src/commands/build/build_native.cpp
    src/commands/build/runtime_snapshot.cpp
    src/commands/run/dev.cpp
    src/commands/build/fmt.cpp
    src/format/format.cpp
    src/commands/build/clean.cpp
    src/commands/pkg/native_install.cpp
    src/commands/pkg/native_install_support.cpp
    src/commands/build/init.cpp
    src/commands/build/create.cpp
    src/commands/run/default_entry.cpp
    src/commands/toolchain/toolchain.cpp
    src/commands/toolchain/toolchain_json.cpp
    src/commands/run/exec.cpp
    src/commands/pkg/pack.cpp
    src/commands/pkg/recompile.cpp
    src/commands/build/install.cpp
    src/commands/pkg/upgrade.cpp
    src/commands/pkg/update.cpp
    src/commands/pkg/publish.cpp
    src/commands/build/link.cpp
    src/commands/editor/editor_plugin.cpp
    src/commands/editor/editor_actions.cpp
    src/commands/editor/editor_install.cpp
    src/commands/editor/editor_detect.cpp
    src/commands/editor/editor_vsix.cpp
    src/commands/editor/editor_process.cpp
    src/commands/editor/editor_prompt.cpp
    src/commands/editor/editor_wizard.cpp
    src/pkg/manifest/package_json.cpp
    src/pkg/cache/package_cache.cpp
    src/pkg/manifest/platform.cpp
    src/pkg/cache/cache_binary.cpp
    src/pkg/cache/cache_build.cpp
    src/pkg/manifest/signatures.cpp
    src/pkg/manifest/source_closure.cpp
    src/pkg/remote/lockfile.cpp
    src/pkg/remote/package_graph.cpp
    src/pkg/remote/package_payload.cpp
    src/pkg/remote/scoped_install.cpp
    src/pkg/remote/install.cpp
    src/pkg/remote/link.cpp
    src/pkg/remote/github.cpp
    src/pkg/remote/github_install.cpp
    src/pkg/remote/update_check.cpp
    src/pkg/remote/update_banner.cpp
    src/pkg/manifest/scripts.cpp
    src/pkg/manifest/json.cpp
    src/pkg/cache/checksum.cpp
    src/archive/inflate.cpp
    src/archive/deflate.cpp
    src/archive/gzip.cpp
    src/archive/tar.cpp
    src/archive/zip.cpp
    src/pkg/remote/cp3pak.cpp
    src/pkg/remote/native_bundle.cpp
    src/pkg/remote/native_pack.cpp
    src/pkg/manifest/semver.cpp
    src/native/libclang/libclang.cpp
    src/native/bindgen/bindgen.cpp
    src/native/bindgen/c_header.cpp
    src/native/bindgen/bindgen_members.cpp
    src/native/bindgen/bindgen_types.cpp
    src/native/bindgen/bindgen_index.cpp
    src/native/libclang/metadata.cpp
    src/native/sdk/sdk.cpp
    src/native/sdk/native_project.cpp
    src/native/sdk/sdk_libs.cpp
)

# Compile every Markdown page plus the viewer into cp3c. This makes the docs
# command work without a checkout or installed docs directory. The document
# tree is deliberately source Markdown organized by chapter and subchapter.
set(CP3_DOCS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../docs")
set(CP3_DOCS_VIEWER "${CP3_DOCS_ROOT}/viewer/index.html")
file(GLOB_RECURSE CP3_DOCS_MARKDOWN CONFIGURE_DEPENDS
    "${CP3_DOCS_ROOT}/content/*.md")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CP3_DOCS_VIEWER}" ${CP3_DOCS_MARKDOWN})
set(CP3_DOCS_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${CP3_DOCS_GENERATED_DIR}")
set(CP3_DOCS_HEADER "${CP3_DOCS_GENERATED_DIR}/cp3_docs_data.hpp")
set(CP3_DOCS_HEADER_TMP "${CP3_DOCS_HEADER}.tmp")
file(WRITE "${CP3_DOCS_HEADER_TMP}"
    "#pragma once\n#include <string_view>\nnamespace cp3::cli::docs {\n"
    "struct Entry { std::string_view slug, title, chapter, markdown; };\n"
    # The tables are `const`, not `constexpr`: clang 21's constexpr step limit
    # is hit while constructing string_view from the large embedded literals.
    "inline const Entry kEntries[] = {\n")
foreach(CP3_DOC IN LISTS CP3_DOCS_MARKDOWN)
    file(READ "${CP3_DOC}" CP3_DOC_TEXT)
    string(REGEX MATCH "^---[\r\n]+title: *([^\r\n]+)[\r\n]+chapter: *([^\r\n]+)[\r\n]+---[ \t]*[\r\n]+"
        CP3_FRONT_MATTER "${CP3_DOC_TEXT}")
    if(NOT CP3_FRONT_MATTER STREQUAL "")
        set(CP3_DOC_TITLE "${CMAKE_MATCH_1}")
        set(CP3_DOC_CHAPTER "${CMAKE_MATCH_2}")
    else()
        # The docs restructure leaves the chapter key off section pages and
        # derives it from the directory layout instead: element pages live
        # under docs/content/<section>/. Fall back to the same derivation
        # here so the embedded viewer still groups them.
        string(REGEX MATCH "^---[\r\n]+title: *([^\r\n]+)([\r\n]+[A-Za-z0-9_-]+: *[^\r\n]+)*[\r\n]+---[ \t]*[\r\n]+"
            CP3_FRONT_MATTER "${CP3_DOC_TEXT}")
        if(CP3_FRONT_MATTER STREQUAL "")
            message(FATAL_ERROR "Documentation page needs title front matter: ${CP3_DOC}")
        endif()
        set(CP3_DOC_TITLE "${CMAKE_MATCH_1}")
        file(RELATIVE_PATH CP3_DOC_REL "${CP3_DOCS_ROOT}/content" "${CP3_DOC}")
        string(REPLACE "\\" "/" CP3_DOC_REL "${CP3_DOC_REL}")
        if(CP3_DOC_REL MATCHES "^([^/]+)/")
            set(CP3_DOC_GROUP "${CMAKE_MATCH_1}")
        else()
            set(CP3_DOC_GROUP "${CP3_DOC_REL}")
            string(REGEX REPLACE "\\.md$" "" CP3_DOC_GROUP "${CP3_DOC_GROUP}")
        endif()
        string(REGEX REPLACE "^[0-9]+-" "" CP3_DOC_GROUP "${CP3_DOC_GROUP}")
        string(REPLACE "-" " " CP3_DOC_CHAPTER "${CP3_DOC_GROUP}")
        separate_arguments(CP3_WORDS UNIX_COMMAND "${CP3_DOC_CHAPTER}")
        set(CP3_CHAPTER_TITLE "")
        foreach(word ${CP3_WORDS})
            string(SUBSTRING "${word}" 0 1 word_head)
            string(SUBSTRING "${word}" 1 -1 word_tail)
            string(TOUPPER "${word_head}" word_head)
            if(CP3_CHAPTER_TITLE STREQUAL "")
                set(CP3_CHAPTER_TITLE "${word_head}${word_tail}")
            else()
                set(CP3_CHAPTER_TITLE "${CP3_CHAPTER_TITLE} ${word_head}${word_tail}")
            endif()
        endforeach()
        set(CP3_DOC_CHAPTER "${CP3_CHAPTER_TITLE}")
    endif()
    # Strip only the title line and any following single-line front matter
    # keys (chapter:, icon:, ...) so pages in either shape lose the fence.
    string(REGEX REPLACE "^---[\r\n]+title: *[^\r\n]+([\r\n]+[A-Za-z0-9_-]+: *[^\r\n]+)*[\r\n]+---[\r\n]+" ""
        CP3_DOC_MARKDOWN_BODY "${CP3_DOC_TEXT}")
    file(RELATIVE_PATH CP3_DOC_SLUG "${CP3_DOCS_ROOT}/content" "${CP3_DOC}")
    string(REPLACE "\\" "/" CP3_DOC_SLUG "${CP3_DOC_SLUG}")
    string(REGEX REPLACE "\\.md$" "" CP3_DOC_SLUG "${CP3_DOC_SLUG}")
    string(SHA256 CP3_DOC_HASH "${CP3_DOC}")
    string(SUBSTRING "${CP3_DOC_HASH}" 0 12 CP3_DOC_HASH)
    set(CP3_DOC_DELIM "CP3D${CP3_DOC_HASH}")
    file(APPEND "${CP3_DOCS_HEADER_TMP}"
        "    {R\"${CP3_DOC_DELIM}(${CP3_DOC_SLUG})${CP3_DOC_DELIM}\", "
        "R\"${CP3_DOC_DELIM}(${CP3_DOC_TITLE})${CP3_DOC_DELIM}\", "
        "R\"${CP3_DOC_DELIM}(${CP3_DOC_CHAPTER})${CP3_DOC_DELIM}\", "
        "R\"${CP3_DOC_DELIM}(${CP3_DOC_MARKDOWN_BODY})${CP3_DOC_DELIM}\"},\n")
endforeach()
file(READ "${CP3_DOCS_VIEWER}" CP3_DOCS_VIEWER_HTML)
string(SHA256 CP3_VIEWER_HASH "${CP3_DOCS_VIEWER_HTML}")
string(SUBSTRING "${CP3_VIEWER_HASH}" 0 12 CP3_VIEWER_HASH)
set(CP3_VIEWER_DELIM "CP3V${CP3_VIEWER_HASH}")
file(APPEND "${CP3_DOCS_HEADER_TMP}"
    "};\ninline const std::string_view kViewerHtml = R\"${CP3_VIEWER_DELIM}(${CP3_DOCS_VIEWER_HTML})${CP3_VIEWER_DELIM}\";\n"
    "}  // namespace cp3::cli::docs\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CP3_DOCS_HEADER_TMP}" "${CP3_DOCS_HEADER}"
    RESULT_VARIABLE CP3_DOCS_COPY_RESULT)
if(NOT CP3_DOCS_COPY_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not update the generated CP3 documentation header")
endif()
file(REMOVE "${CP3_DOCS_HEADER_TMP}")

add_library(cp3_cli STATIC ${cp3_cli_sources})
target_include_directories(cp3_cli PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# Private headers resolve as `detail/...` from every unit subdirectory.
target_include_directories(cp3_cli PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(cp3_cli PRIVATE "${CP3_DOCS_GENERATED_DIR}")

# -----------------------------------------------------------------------------
# libclang C API headers for `native-install`.
#
# Only the declarations are needed at build time: libclang itself is loaded
# dynamically at runtime from the user's LLVM installation (CP3_LIBCLANG may
# override the search), so building cp3c never requires LLVM to be present.
#
# The public clang-c headers are vendored under vendor/third_party/clang-c/include
# (Apache-2.0 WITH LLVM-exception, pinned in vendor/third_party/clang-c/VERSION.txt),
# which keeps `cmake -S . -B build` working on a machine without LLVM. Point
# -DCP3_LIBCLANG_INCLUDE_DIR=<dir> at a system LLVM include directory to build
# against that copy instead.
# -----------------------------------------------------------------------------
if(NOT CP3_LIBCLANG_INCLUDE_DIR)
    set(CP3_LIBCLANG_INCLUDE_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../vendor/third_party/clang-c/include")
endif()
if(NOT EXISTS "${CP3_LIBCLANG_INCLUDE_DIR}/clang-c/Index.h")
    message(FATAL_ERROR
        "clang-c/Index.h was not found under '${CP3_LIBCLANG_INCLUDE_DIR}'. "
        "The vendored copy in vendor/third_party/clang-c/include is missing, or "
        "-DCP3_LIBCLANG_INCLUDE_DIR points at a directory without the libclang "
        "C API headers (for example 'C:/Program Files/LLVM/include').")
endif()
target_include_directories(cp3_cli PRIVATE "${CP3_LIBCLANG_INCLUDE_DIR}")

# -----------------------------------------------------------------------------
# cp3c lsp - the language server module (src/lsp/**, PKG-CONTRACTS sec.2/sec.5).
#
# The module keeps its own directory, public header and private detail headers,
# but its translation units are compiled into cp3_cli: the contract says ONE
# product binary (`cp3c lsp`, never a second executable) and src/CMakeLists.txt
# (where a new module target would be registered) is outside the LSP
# workstream's file scope. The include dir makes `cp3/lsp.hpp` resolvable from
# both src/lsp and src/cli.
# -----------------------------------------------------------------------------
set(cp3_lsp_dir "${CMAKE_CURRENT_SOURCE_DIR}/../lsp")
target_sources(cp3_cli PRIVATE
    "${cp3_lsp_dir}/src/json.cpp"
    "${cp3_lsp_dir}/src/framing.cpp"
    "${cp3_lsp_dir}/src/text.cpp"
    "${cp3_lsp_dir}/src/protocol.cpp"
    "${cp3_lsp_dir}/src/server.cpp"
    "${cp3_lsp_dir}/src/intel.cpp"
)
# src/lsp/src resolves the module's `detail/...` private headers. It is
# appended AFTER src/cli/src so CLI units keep resolving their own `detail/...`
# headers first; the two sets collide only if an LSP header were named exactly
# like a CLI one, which the lsp_*/no-overlap names deliberately prevent.
target_include_directories(cp3_cli PRIVATE "${cp3_lsp_dir}/include"
                                           "${cp3_lsp_dir}/src")

# -----------------------------------------------------------------------------
# cp3c dap - the debug adapter module (src/dap/**, cp3/dap.hpp).
#
# Same shape as the LSP module above, for the same reason (ONE product binary:
# `cp3c dap`, never a second executable) and with the same collision rule: the
# module's private headers are named dap_*/mi/process/session, none of which
# exists under src/cli/src or src/lsp/src.
# -----------------------------------------------------------------------------
set(cp3_dap_dir "${CMAKE_CURRENT_SOURCE_DIR}/../dap")
target_sources(cp3_cli PRIVATE
    "${cp3_dap_dir}/src/json.cpp"
    "${cp3_dap_dir}/src/framing.cpp"
    "${cp3_dap_dir}/src/mi.cpp"
    "${cp3_dap_dir}/src/process.cpp"
    "${cp3_dap_dir}/src/session.cpp"
    "${cp3_dap_dir}/src/session_queries.cpp"
    "${cp3_dap_dir}/src/server.cpp"
    "${cp3_dap_dir}/src/server_requests.cpp"
)
target_include_directories(cp3_cli PRIVATE "${cp3_dap_dir}/include"
                                           "${cp3_dap_dir}/src")

target_link_libraries(cp3_cli PUBLIC
    cp3_common cp3_lexer cp3_parser cp3_modules cp3_sema cp3_codegen)
cp3_set_warnings(cp3_cli)
if(WIN32)
    target_link_libraries(cp3_cli PRIVATE ws2_32)
endif()
