# Build modules in dependency order. Each module owns its sources and headers.
# Feature sources in language/ and std/ are compiled by the stages that use them.
add_subdirectory(common)
add_subdirectory(lexer)
add_subdirectory(parser)
add_subdirectory(modules)
add_subdirectory(sema)
add_subdirectory(codegen)
add_subdirectory(runtime)

# Editor protocols expose their public entry points to the CLI.
add_subdirectory(lsp)
add_subdirectory(dap)
add_subdirectory(cli)
add_subdirectory(app)
