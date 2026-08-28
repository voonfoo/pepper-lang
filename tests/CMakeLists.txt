include(FetchContent)
FetchContent_Declare(
    unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG v2.6.1
)
FetchContent_MakeAvailable(unity)

# Enable double-precision floating-point assertions in Unity
target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)

# Helper function to create a test executable
function(pepper_add_test test_name test_source)
    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name} PRIVATE pepper_lib unity)
    target_compile_options(${test_name} PRIVATE ${PEPPER_WARNINGS})
    # Suppress MSVC warnings for safe C functions (C4996) and constant conditionals (C4127)
    target_compile_definitions(${test_name} PRIVATE
        $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
    )
    target_compile_options(${test_name} PRIVATE
        $<$<C_COMPILER_ID:MSVC>:/wd4127>
    )
    add_test(NAME ${test_name} COMMAND ${test_name})
endfunction()

pepper_add_test(test_arena test_arena.c)
pepper_add_test(test_array test_array.c)
pepper_add_test(test_table test_table.c)
pepper_add_test(test_lexer_basic test_lexer_basic.c)
pepper_add_test(test_lexer_literals test_lexer_literals.c)
pepper_add_test(test_lexer_indent test_lexer_indent.c)
pepper_add_test(test_lexer_errors test_lexer_errors.c)
pepper_add_test(test_parser_expr test_parser_expr.c)
pepper_add_test(test_parser_stmt test_parser_stmt.c)
pepper_add_test(test_parser_integration test_parser_integration.c)
pepper_add_test(test_checker_expr test_checker_expr.c)
pepper_add_test(test_checker_fn test_checker_fn.c)
pepper_add_test(test_value test_value.c)
pepper_add_test(test_compiler test_compiler.c)
pepper_add_test(test_vm test_vm.c)
pepper_add_test(test_diagnostic test_diagnostic.c)
pepper_add_test(test_integration test_integration.c)
pepper_add_test(test_regression test_regression.c)

# Self-hosting Phase 0 gates (sources are stubs until each gate lands).
pepper_add_test(test_gate_assert test_gate_assert.c)
pepper_add_test(test_gate_bytes test_gate_bytes.c)
pepper_add_test(test_gate_str test_gate_str.c)

# Golden-output regression test for deterministic example programs.
# Not available with the MSVC generator's per-config layout in the same way;
# guarded to Unix shells where the helper script runs.
if(NOT WIN32)
    add_test(NAME golden_examples
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/golden_test.sh $<TARGET_FILE:pepper_exe>)
endif()
