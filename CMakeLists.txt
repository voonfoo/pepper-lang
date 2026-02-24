cmake_minimum_required(VERSION 3.20)
project(pepper LANGUAGES C VERSION 0.1.0)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Sanitizers in Debug builds (global — must apply to all targets for consistent linking)
add_compile_options(
    $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fsanitize=address,undefined>
    $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fno-omit-frame-pointer>
    $<$<AND:$<CONFIG:Debug>,$<C_COMPILER_ID:MSVC>>:/fsanitize=address>
)
add_link_options(
    $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fsanitize=address,undefined>
)

# Strict warnings for our code only (not third-party like Unity)
set(PEPPER_WARNINGS
    $<$<C_COMPILER_ID:MSVC>:/W4>
    $<$<C_COMPILER_ID:MSVC>:/WX>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wextra>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Werror>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wpedantic>
)

# Main library
add_subdirectory(src)

# Tests
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
