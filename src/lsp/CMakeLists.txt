add_library(cp3_lsp STATIC
    src/framing.cpp
    src/intel.cpp
    src/json.cpp
    src/protocol.cpp
    src/server.cpp
    src/text.cpp
)
target_include_directories(cp3_lsp
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(cp3_lsp PRIVATE cp3_common)
cp3_set_warnings(cp3_lsp)
