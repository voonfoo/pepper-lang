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
    stdlib/math_mod.c
    stdlib/str_mod.c
    stdlib/io_mod.c
)

target_include_directories(pepper_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pepper_lib PRIVATE ${PEPPER_WARNINGS})

# Link libm on non-MSVC platforms (Linux requires explicit linking of math.h functions)
if(NOT MSVC)
    target_link_libraries(pepper_lib PUBLIC m)
endif()
