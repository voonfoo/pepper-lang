# Linenoise: third-party line editing library (compiled without -Werror)
if(NOT MSVC)
    add_library(linenoise_lib STATIC repl/linenoise.c)
    target_include_directories(linenoise_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    # No PEPPER_WARNINGS for third-party code.
    # Linenoise uses POSIX functions (strdup, strcasecmp, fchmod, fileno) that
    # are not declared under strict -std=c17 without POSIX feature macros.
    # Without this, strdup's return value is implicitly typed as 'int',
    # truncating 64-bit pointers and causing SEGV crashes.
    target_compile_definitions(linenoise_lib PRIVATE _DEFAULT_SOURCE)
endif()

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
    repl/repl.c
)

target_include_directories(pepper_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pepper_lib PRIVATE ${PEPPER_WARNINGS})

# Link linenoise on non-MSVC platforms (linenoise requires POSIX termios)
if(NOT MSVC)
    target_link_libraries(pepper_lib PUBLIC linenoise_lib)
endif()

# Link libm on non-MSVC platforms (Linux requires explicit linking of math.h functions)
if(NOT MSVC)
    target_link_libraries(pepper_lib PUBLIC m)
endif()
