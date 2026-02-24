add_library(pepper_lib STATIC
    common/arena.c
    common/array.c
    common/table.c
    common/strings.c
    lexer/token.c
    lexer/lexer.c
)

target_include_directories(pepper_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
