add_library(pepper_lib STATIC
    common/arena.c
    common/array.c
    common/table.c
    common/strings.c
    lexer/token.c
    lexer/lexer.c
    parser/ast.c
    parser/parser.c
    checker/checker.c
    compiler/chunk.c
    vm/value.c
    vm/object.c
    compiler/compiler.c
    diagnostic/diagnostic.c
    debug/debug.c
    vm/vm.c
    stdlib/stdlib.c
)

target_include_directories(pepper_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pepper_lib PRIVATE ${PEPPER_WARNINGS})
