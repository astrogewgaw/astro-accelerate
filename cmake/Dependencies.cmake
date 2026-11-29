# Third-party dependencies, managed with CPM.cmake
# (https://github.com/cpm-cmake/CPM.cmake, vendored as cmake/CPM.cmake).
#
# Each dependency is declared with CPMFindPackage: CMake first looks for an
# installed package of the pinned version with find_package (for example from
# a conda environment or a system package manager), and only downloads and
# builds the pinned release if none is found. Useful options:
#
#   -DCPM_DOWNLOAD_ALL=ON          always download, ignore installed packages
#   -DCPM_USE_LOCAL_PACKAGES=ON    prefer installed packages for CPMAddPackage too
#   -DCPM_SOURCE_CACHE=<dir>       share downloaded sources between build trees
#                                  (or set the CPM_SOURCE_CACHE environment variable)
#
# None of these dependencies appears in the public headers of the library, so
# they are linked privately and do not become part of the installed CMake
# package.

include(${CMAKE_CURRENT_LIST_DIR}/CPM.cmake)

# Taskflow: task graph used to run the pipeline stages (header-only).
CPMFindPackage(
	NAME Taskflow
	VERSION 4.1.0
	GITHUB_REPOSITORY taskflow/taskflow
	GIT_TAG v4.1.0
	EXCLUDE_FROM_ALL YES
	SYSTEM YES
	OPTIONS
		"TF_BUILD_TESTS OFF"
		"TF_BUILD_EXAMPLES OFF"
		"TF_BUILD_BENCHMARKS OFF"
		"TF_BUILD_CUDA OFF"
		"TF_BUILD_SYCL OFF"
)

# spdlog: backend of the logging facility (src/aa_log.cpp). Built as a
# position independent static library when downloaded, since it is linked
# into the shared libastroaccelerate.
CPMFindPackage(
	NAME spdlog
	VERSION 1.17.0
	GITHUB_REPOSITORY gabime/spdlog
	GIT_TAG v1.17.0
	EXCLUDE_FROM_ALL YES
	SYSTEM YES
	OPTIONS
		"SPDLOG_BUILD_PIC ON"
		"SPDLOG_INSTALL OFF"
		"SPDLOG_BUILD_EXAMPLE OFF"
		"SPDLOG_BUILD_TESTS OFF"
		"SPDLOG_BUILD_BENCH OFF"
)

# toml++: parser of the TOML settings files (src/aa_settings.cpp, header-only).
CPMFindPackage(
	NAME tomlplusplus
	VERSION 3.5.1
	GITHUB_REPOSITORY marzer/tomlplusplus
	GIT_TAG v3.5.1
	EXCLUDE_FROM_ALL YES
	SYSTEM YES
)

# CLI11: command line parser of the astro-accelerate executable
# (src/aa_main.cpp, header-only).
CPMFindPackage(
	NAME CLI11
	VERSION 2.7.2
	GITHUB_REPOSITORY CLIUtils/CLI11
	GIT_TAG v2.7.2
	EXCLUDE_FROM_ALL YES
	SYSTEM YES
	OPTIONS
		"CLI11_PRECOMPILED OFF"
		"CLI11_BUILD_TESTS OFF"
		"CLI11_BUILD_EXAMPLES OFF"
		"CLI11_BUILD_DOCS OFF"
		"CLI11_INSTALL OFF"
)
