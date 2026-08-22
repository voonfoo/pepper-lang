cmake_minimum_required(VERSION 3.20)
project(pepper LANGUAGES C VERSION 0.1.0)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Sanitizers in Debug builds (global — must apply to all targets for consistent linking).
# Can be turned off (e.g. on macOS 15 + AppleClang 17, where the ASan runtime
# deadlocks at startup) with -DPEPPER_ENABLE_SANITIZERS=OFF for a runnable Debug build.
option(PEPPER_ENABLE_SANITIZERS "Enable ASan/UBSan in Debug builds (non-MSVC)" ON)
if(PEPPER_ENABLE_SANITIZERS)
    add_compile_options(
        $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fsanitize=address,undefined>
        $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fno-omit-frame-pointer>
    )
    add_link_options(
        $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fsanitize=address,undefined>
    )
endif()

# Optimization in Release builds
add_compile_options(
    $<$<AND:$<CONFIG:Release>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-O2>
    $<$<AND:$<CONFIG:Release>,$<C_COMPILER_ID:MSVC>>:/O2>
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

# Pepper executable (CLI entry point)
add_executable(pepper_exe src/main.c)
set_target_properties(pepper_exe PROPERTIES OUTPUT_NAME pepper)
target_link_libraries(pepper_exe PRIVATE pepper_lib)
target_compile_options(pepper_exe PRIVATE ${PEPPER_WARNINGS})
# Inject the project version so `pepper --version` stays in sync with CMake.
target_compile_definitions(pepper_exe PRIVATE PEPPER_VERSION="${PROJECT_VERSION}")

# Install rule: `cmake --install build` places the `pepper` binary in <prefix>/bin.
include(GNUInstallDirs)
install(TARGETS pepper_exe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Tests
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
