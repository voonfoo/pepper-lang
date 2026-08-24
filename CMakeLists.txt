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

option(PEPPER_ENABLE_LTO "Enable link-time optimization in Release builds" ON)
if(PEPPER_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT PEPPER_IPO_SUPPORTED OUTPUT PEPPER_IPO_ERROR)
    if(PEPPER_IPO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(STATUS "Release LTO unavailable: ${PEPPER_IPO_ERROR}")
    endif()
endif()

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

# ---- Web REPL (WASM): served by the Docusaurus site on GitHub Pages ----
# Build with:
#   emcmake cmake -B build-wasm -DCMAKE_BUILD_TYPE=Release -DPEPPER_ENABLE_SANITIZERS=OFF
#   cmake --build build-wasm --target pepper_wasm
# Outputs website/static/repl/pepper-repl.js + .wasm, loaded by
# website/src/components/PepperRepl.
if(EMSCRIPTEN)
    add_executable(pepper_wasm src/repl/web_main.c)
    target_link_libraries(pepper_wasm PRIVATE pepper_lib)
    target_compile_options(pepper_wasm PRIVATE ${PEPPER_WARNINGS})
    set_target_properties(pepper_wasm PROPERTIES
        OUTPUT_NAME "pepper-repl"
        SUFFIX ".js"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/website/static/repl")
    target_link_options(pepper_wasm PRIVATE
        # Modular JS factory: window.createPepperRepl() from the web page.
        "-sMODULARIZE=1"
        "-sEXPORT_NAME=createPepperRepl"
        # Keep the runtime + persistent VM alive across ccall invocations.
        "-sINVOKE_RUN=0"
        "-sEXIT_RUNTIME=0"
        "-sALLOW_MEMORY_GROWTH=1"
        # Headroom so deeply nested user expressions don't blow the C stack.
        "-sSTACK_SIZE=2097152"
        # 'node' additionally allows running smoke tests of the module from CI.
        "-sENVIRONMENT=web,node"
        "-sEXPORTED_FUNCTIONS=[\"_web_repl_init\",\"_web_repl_eval\",\"_web_repl_input_incomplete\",\"_web_repl_completions\",\"_web_repl_shutdown\",\"_pepper_wasm_abi_version\",\"_free\"]"
        "-sEXPORTED_RUNTIME_METHODS=[\"ccall\",\"UTF8ToString\"]"
    )
endif()

# Tests
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
