set(TEST_NAME test_pipeline_scheduler)
message(STATUS "INFO: Add ${TEST_NAME}")

# CPU-only test of the Taskflow pipeline scheduler with mock stages.
# It does not link against CUDA or astroaccelerate and runs without a GPU.
add_executable(${TEST_NAME} "${CMAKE_CURRENT_LIST_DIR}/${TEST_NAME}.cpp")
set_target_properties(${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
target_include_directories(${TEST_NAME} PRIVATE "${PROJECT_SOURCE_DIR}/include")
target_compile_options(${TEST_NAME} PRIVATE -Wall -Wpedantic -Wextra)
target_link_libraries(${TEST_NAME} PRIVATE Taskflow::Taskflow)
add_test(NAME ${TEST_NAME} COMMAND tests/${TEST_NAME})
set_tests_properties(${TEST_NAME} PROPERTIES PASS_REGULAR_EXPRESSION "Test passed")
set_tests_properties(${TEST_NAME} PROPERTIES FAIL_REGULAR_EXPRESSION "Test failed")
