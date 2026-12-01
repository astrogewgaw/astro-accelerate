set(TEST_NAME test_settings)
message(STATUS "INFO: Add ${TEST_NAME}")

# CPU-only test of the TOML settings reader (aa_settings.hpp).
add_executable(${TEST_NAME} "${CMAKE_CURRENT_LIST_DIR}/${TEST_NAME}.cpp")
set_target_properties(${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
target_compile_definitions(${TEST_NAME} PRIVATE AA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(${TEST_NAME} PRIVATE astroaccelerate)
add_test(NAME ${TEST_NAME} COMMAND tests/${TEST_NAME})
set_tests_properties(${TEST_NAME} PROPERTIES PASS_REGULAR_EXPRESSION "Test passed")
set_tests_properties(${TEST_NAME} PROPERTIES FAIL_REGULAR_EXPRESSION "Test failed")
