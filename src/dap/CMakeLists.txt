add_library(cp3_dap STATIC
    src/framing.cpp
    src/json.cpp
    src/mi.cpp
    src/process.cpp
    src/server.cpp
    src/server_requests.cpp
    src/session.cpp
    src/session_queries.cpp
)
target_include_directories(cp3_dap
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(cp3_dap PRIVATE cp3_common)
cp3_set_warnings(cp3_dap)
