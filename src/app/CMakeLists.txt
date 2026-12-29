# Product entry point and platform resources.
add_executable(cp3c "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
target_link_libraries(cp3c PRIVATE cp3_cli)
if(MINGW)
    enable_language(RC)
    target_sources(cp3c PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/windows/cp3c.rc")
elseif(MSVC)
    target_link_options(cp3c PRIVATE "/MANIFEST:EMBED" "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/windows/cp3c.manifest")
endif()
if(MINGW OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../vendor/third_party/mimalloc"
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
