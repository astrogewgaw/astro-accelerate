# Check if cmake has the required version
cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

# Translate the CUDA_ARCH option into CMAKE_CUDA_ARCHITECTURES.
# This has to happen before project() enables the CUDA language, otherwise
# CMake caches the compiler default architectures. CUDA_ARCH always takes
# precedence, so that re-running CMake keeps the requested architectures.
set(CUDA_ARCH "ALL" CACHE STRING
	"CUDA architectures: ALL, native, or a semicolon separated list such as 7.5;8.6")
message("-- INFO: CUDA_ARCH is ${CUDA_ARCH}.")
message("-- INFO: The target CUDA architecture can be specified using:")
message("-- INFO:   -DCUDA_ARCH=\"<arch>\"")
message("-- INFO: where <arch> is one or more of:")
message("-- INFO:   5.0, 5.2, 6.0, 6.1, 6.2, 7.0, 7.5, 8.0, 8.6, 8.9, 9.0, native or ALL.")
message("-- INFO: Separate multiple architectures with semicolons.")
set(AA_CUDA_ARCHITECTURES "")
foreach(ARCH ${CUDA_ARCH})
	if(ARCH MATCHES "^(ALL|[Aa]ll)$")
		list(APPEND AA_CUDA_ARCHITECTURES 50 52 60 61 62 70 75 80 86 89 90)
	elseif(ARCH MATCHES "^(native|NATIVE)$")
		list(APPEND AA_CUDA_ARCHITECTURES native)
	elseif(ARCH MATCHES "^[0-9]+\\.[0-9]$")
		string(REPLACE "." "" ARCH_NUMBER "${ARCH}")
		list(APPEND AA_CUDA_ARCHITECTURES ${ARCH_NUMBER})
	elseif(ARCH MATCHES "^[0-9][0-9]+$")
		list(APPEND AA_CUDA_ARCHITECTURES ${ARCH})
	else()
		message(FATAL_ERROR "-- CUDA_ARCH ${ARCH} not recognised or not defined")
	endif()
endforeach()
list(REMOVE_DUPLICATES AA_CUDA_ARCHITECTURES)
set(CMAKE_CUDA_ARCHITECTURES ${AA_CUDA_ARCHITECTURES} CACHE STRING
	"CUDA architectures (set through CUDA_ARCH)" FORCE)

project(astro-accelerate LANGUAGES CXX CUDA)
set(PROJECT_NAME astro-accelerate)
set(PROJECT_VERSION 1.3.1)	# Tagged release version
set(PROJECT_LIB_NAME ASTRO_ACCELERATE)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(JoinPaths)

# Language standards
# Host code is C++20 because Taskflow 4 requires it. Device code stays at
# C++17; Taskflow headers are only included from host (.cpp) sources.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CUDA_STANDARD 17)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_EXTENSIONS OFF)

# Set date and time of build
string(TIMESTAMP ASTRO_ACCELERATE_BUILD_DATE_UTC "%d/%m/%Y" UTC)
string(TIMESTAMP ASTRO_ACCELERATE_BUILD_TIME_UTC "%H:%M:%S" UTC)
if(NOT ASTRO_ACCELERATE_BUILD_DATE_UTC)
set(ASTRO_ACCELERATE_BUILD_DATE_UTC "EMPTY")
endif()
if(NOT ASTRO_ACCELERATE_BUILD_TIME_UTC)
set(ASTRO_ACCELERATE_BUILD_TIME_UTC "EMPTY")
endif()

# Setup Doxygen
option(ENABLE_DOCS "Enable docs" OFF)
if(${ENABLE_DOCS})
	message("-- INFO: DOCS enabled.")
	set(doc_all_target "ALL")
	if(NOT DOC_INSTALL_DIR)
	       set (DOC_INSTALL_DIR ${MODULES_INSTALL_DIR}/doc)
	       message("-- INFO: DOC_INSTALL_DIR ${DOC_INSTALL_DIR}")
	endif(NOT DOC_INSTALL_DIR)
	include(cmake/doxygen.cmake)
endif()

# Find Git and Git info
find_package(Git)
if(GIT_FOUND)
  message("-- INFO: Git found: ${GIT_EXECUTABLE}")
  execute_process(COMMAND git log -1 --format=%H
  	          WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
		  OUTPUT_VARIABLE GIT_COMMIT_HASH
		  OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()

# Dependencies
find_package(CUDAToolkit REQUIRED)
find_package(OpenMP REQUIRED COMPONENTS CXX)
# Taskflow's version file only accepts an exact minor version match, so
# check the major version by hand.
find_package(Taskflow REQUIRED)
if(Taskflow_VERSION VERSION_LESS 4.0)
	message(FATAL_ERROR "-- Taskflow 4.0 or newer is required, found ${Taskflow_VERSION}")
endif()
message("-- INFO: Taskflow found: ${Taskflow_DIR} (version ${Taskflow_VERSION})")

# Values used by the configured version header
set(CUDA_VERSION_MAJOR ${CUDAToolkit_VERSION_MAJOR})
set(CUDA_VERSION_MINOR ${CUDAToolkit_VERSION_MINOR})
set(CUDA_VERSION_STRING ${CUDAToolkit_VERSION})
string(REPLACE ";" "," ASTRO_ACCELERATE_CUDA_ARCH_VERSION "${CMAKE_CUDA_ARCHITECTURES}")
set(ASTRO_ACCELERATE_CUDA_SM_VERSION "${ASTRO_ACCELERATE_CUDA_ARCH_VERSION}")
message("-- INFO: Building CUDA device code for architectures ${CMAKE_CUDA_ARCHITECTURES}")

option(LOGGING_FACILITY "Enable logging facility" ON)
if(${LOGGING_FACILITY})
	message("-- INFO: LOGGING_FACILITY ON")
	set(AA_LOGGING_FACILITY_VALUE 1)
else()
	message("-- INFO: LOGGING_FACILITY OFF")
	set(AA_LOGGING_FACILITY_VALUE 0)
endif()

# Configure file
list(APPEND CMAKE_PREFIX_PATH "${PROJECT_SOURCE_DIR}/cmake")
configure_file("${PROJECT_SOURCE_DIR}/cmake/version.h.in" "${PROJECT_SOURCE_DIR}/include/aa_version.hpp")

# Python configure file
configure_file("${PROJECT_SOURCE_DIR}/cmake/py_astro_accelerate.py.in" "${PROJECT_SOURCE_DIR}/python/py_astro_accelerate.py")

# Compile definitions and options shared by the library, the executable,
# the examples and the tests. Consumers get them by linking against
# astroaccelerate_options (transitively through astroaccelerate).
add_library(astroaccelerate_options INTERFACE)
target_compile_definitions(astroaccelerate_options INTERFACE
	GIT_COMMIT_HASH=${GIT_COMMIT_HASH}
	ASTRO_ACCELERATE_LOGGING_FACILITY_ENABLE=${AA_LOGGING_FACILITY_VALUE}
	ASTRO_ACCELERATE_VERSION_H_DEFINED=1
)
target_compile_options(astroaccelerate_options INTERFACE
	$<$<COMPILE_LANGUAGE:CXX>:-O3 -Wall -Wpedantic -Wextra>
	$<$<COMPILE_LANGUAGE:CUDA>:--use_fast_math -g -lineinfo -Xptxas=-O3 -Xcompiler=-O3,-Wall -Wno-deprecated-gpu-targets>
)
target_include_directories(astroaccelerate_options INTERFACE
	$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
	$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
	$<INSTALL_INTERFACE:include/aa>
)
target_link_libraries(astroaccelerate_options INTERFACE
	CUDA::cudart
	CUDA::cufft
	CUDA::curand
	OpenMP::OpenMP_CXX
	Taskflow::Taskflow
)
# nvcc does not accept the host OpenMP flag directly
target_compile_options(astroaccelerate_options INTERFACE
	$<$<COMPILE_LANGUAGE:CUDA>:-Xcompiler=-fopenmp>
)

# Status information
message(STATUS "Using: ${CMAKE_CXX_COMPILER} with compiler ID ${CMAKE_CXX_COMPILER_ID} and compiler version ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "Using: ${CMAKE_CUDA_COMPILER} version ${CMAKE_CUDA_COMPILER_VERSION}")

# CUDA library object
file(GLOB_RECURSE GPU_SOURCE_FILES CONFIGURE_DEPENDS "src/*.cu" "src/*.cpp")
list(FILTER GPU_SOURCE_FILES EXCLUDE REGEX ".*/src/aa_main\\.cpp$")
add_library(astroaccelerate SHARED ${GPU_SOURCE_FILES})
target_link_libraries(astroaccelerate PUBLIC astroaccelerate_options)
set_target_properties(astroaccelerate PROPERTIES
	CUDA_SEPARABLE_COMPILATION OFF
	POSITION_INDEPENDENT_CODE ON
)

# Standalone executable to link against CUDA library
add_executable(${PROJECT_NAME} src/aa_main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE astroaccelerate)

install(TARGETS ${PROJECT_NAME} astroaccelerate astroaccelerate_options EXPORT ${PROJECT_NAME}Config
	ARCHIVE DESTINATION lib
	LIBRARY DESTINATION lib
	RUNTIME DESTINATION bin
)

# copy header files
install(DIRECTORY include/ DESTINATION include/aa
FILES_MATCHING PATTERN "*.hpp")

# Create/export CMAKE config file for dependency
install(EXPORT ${PROJECT_NAME}Config DESTINATION cmake)
export(TARGETS ${PROJECT_NAME} astroaccelerate astroaccelerate_options FILE ${PROJECT_NAME}Config.cmake)

# Create pkg_config
join_paths(CMAKE_INSTALL_LIBDIR "lib/pkgconfig" "${prefix}")

set(DEST_DIR "${CMAKE_INSTALL_LIBDIR}")
configure_file(
  "${PROJECT_SOURCE_DIR}/astroaccelerate.pc.in"
  "${PROJECT_BINARY_DIR}/astroaccelerate.pc"
  @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/astroaccelerate.pc" DESTINATION "${CMAKE_INSTALL_LIBDIR}")

# Add tests/ directory
option(ENABLE_TESTS "Enable tests" OFF)
if(${ENABLE_TESTS})
	message(STATUS "INFO: ENABLE_TESTS ON")
	enable_testing()
	include(tests/CMakeLists.txt)
endif()

add_subdirectory(examples)
