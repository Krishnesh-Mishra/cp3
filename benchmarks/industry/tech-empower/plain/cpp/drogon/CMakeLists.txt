cmake_minimum_required(VERSION 3.16)

project(tech-empower-plain-cpp-drogon LANGUAGES CXX)

# Single-config generators (Ninja/MinGW) ignore `cmake --build --config
# Release`, and an empty build type would link vcpkg's debug imported
# locations unoptimized; default to Release in that case only.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# DrogonConfig.cmake does find_dependency(ZLIB) in module mode. CMake's
# FindZLIB on WIN32 searches lib names z/zlib, but a vcpkg x64-mingw-static
# install ships lib/libzs.a, so preset ZLIB_LIBRARY (the manual override
# FindZLIB documents) when that file is present in a prefix. No-op for
# MSVC/vcpkg-toolchain builds, where lib/libzs.a does not exist.
if(NOT ZLIB_LIBRARY)
    foreach(_prefix IN LISTS CMAKE_PREFIX_PATH)
        if(EXISTS "${_prefix}/lib/libzs.a")
            set(ZLIB_LIBRARY "${_prefix}/lib/libzs.a" CACHE FILEPATH "zlib library")
            if(NOT ZLIB_INCLUDE_DIR AND EXISTS "${_prefix}/include/zlib.h")
                set(ZLIB_INCLUDE_DIR "${_prefix}/include" CACHE PATH "zlib include dir")
            endif()
            break()
        endif()
    endforeach()
endif()

find_package(Drogon CONFIG REQUIRED)

# DrogonConfig uses CMake's module-mode FindPostgreSQL, whose
# PostgreSQL::PostgreSQL imported target points only at libpq. A vcpkg
# x64-mingw-static libpq is split across libpq/libpgport/libpgcommon
# (see lib/pkgconfig/libpq.pc Libs:) and also needs secur32 for SSPI, so
# append those archives to the imported target's interface (right after
# libpq, before zlib/openssl in Drogon's link line). Guarded on the
# MinGW archive names; a no-op for MSVC/vcpkg-toolchain builds.
if(TARGET PostgreSQL::PostgreSQL)
    foreach(_prefix IN LISTS CMAKE_PREFIX_PATH)
        if(EXISTS "${_prefix}/lib/libpgport.a" AND EXISTS "${_prefix}/lib/libpgcommon.a")
            # Repeated: libpgport and libpgcommon reference each other, and
            # the win32 import libs must follow them on the link line.
            set_property(TARGET PostgreSQL::PostgreSQL APPEND PROPERTY
                INTERFACE_LINK_LIBRARIES
                "${_prefix}/lib/libpgport.a"
                "${_prefix}/lib/libpgcommon.a"
                "${_prefix}/lib/libpgport.a"
                "${_prefix}/lib/libpgcommon.a"
                secur32 advapi32 shell32 ws2_32)
            break()
        endif()
    endforeach()
endif()

add_executable(tech-empower-plain-cpp-drogon main.cpp)
target_link_libraries(tech-empower-plain-cpp-drogon PRIVATE Drogon::Drogon)
