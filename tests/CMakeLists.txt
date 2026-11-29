# CMakeLists.txt for tests
include(CTest)

include(tests/test_filterbank_metadata_1.cmake)
include(tests/test_ddtr_strategy_1.cmake)
include(tests/test_ddtr_strategy_2.cmake)
# test_periodicity_strategy_1 is disabled: it uses aa_periodicity_plan and
# aa_periodicity_strategy constructors that no longer exist and does not compile.
#include(tests/test_periodicity_strategy_1.cmake)
include(tests/test_device_memory_request.cmake)
include(tests/test_single_pulse_search_scan_1.cmake)
include(tests/test_ddtr_fakesignal_single.cmake)
include(tests/test_ddtr_fakesignal_period.cmake)

include(tests/test_pipeline_scheduler.cmake)
include(tests/test_log_facility.cmake)
include(tests/test_settings.cmake)
