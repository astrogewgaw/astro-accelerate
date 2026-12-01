set(TEST_NAME test_single_pulse_search_scan_1)
message(STATUS "INFO: Add ${TEST_NAME}")

add_executable(${TEST_NAME} "${CMAKE_CURRENT_LIST_DIR}/${TEST_NAME}.cpp")

set_target_properties(${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
target_sources(${TEST_NAME}
               PUBLIC
			   "include/aa_params.hpp"
			   "include/aa_device_info.hpp"
               "include/aa_device_SPS_long_kernel.hpp"
)
target_link_libraries(${TEST_NAME} PRIVATE astroaccelerate)
add_test(NAME ${TEST_NAME} COMMAND tests/${TEST_NAME})
set_tests_properties(${TEST_NAME} PROPERTIES PASS_REGULAR_EXPRESSION "Test OK. Passed")
set_tests_properties(${TEST_NAME} PROPERTIES FAIL_REGULAR_EXPRESSION "Test not passed")
