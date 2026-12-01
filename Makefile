################################################################################
# Makefile for astro-accelerate
#
# Description: Custom Makefile that can be used instead of CMakeLists.txt
#
################################################################################
CUDA	:= $(CUDA_INSTALL_PATH)
INC	:= -I$(CUDA)include -I$(CUDA)samples/common/inc/
LIB	:= $(CUDA)/lib64
BUILD_DIR	:=./obj/
ASTROLIB_DIR	:=./
SRC_DIR		:= src/

# src/aa_main.cpp contains main() of the standalone executable and is not part of the library
MAIN_FILE := src/aa_main.cpp
CPP_FILES := $(filter-out $(MAIN_FILE),$(wildcard src/*.cpp))
CU_FILES := ${wildcard src/*.cu}
OBJ_FILES := $(addprefix obj/,$(notdir $(CPP_FILES:.cpp=.o))) $(addprefix obj/,$(notdir $(CU_FILES:.cu=.o)))
EXAMPLES_FILES := examples_dedispersion examples_periodicity examples_dedispersion_and_analysis examples_filterbank_dedispersion

CXXFLAGS	:= -O3
LDFLAGS		= `root-config --libs`
COMPILEJOBS	= astro-accelerate
HEADERS		= include/*.hpp include/*.cuh
# Third-party libraries. The CMake build obtains them automatically (see
# cmake/Dependencies.cmake); with this Makefile they must be installed and
# their locations given with the variables below.
# Taskflow (header-only, https://github.com/taskflow/taskflow):
# set TASKFLOW_INCLUDE to the directory that contains taskflow/taskflow.hpp.
TASKFLOW_INCLUDE	?= /usr/local/include
# spdlog (https://github.com/gabime/spdlog), compiled library:
# set SPDLOG_INCLUDE and SPDLOG_LIBDIR to its include and library directories.
# If spdlog was built against an external fmt library (e.g. from conda-forge),
# use SPDLOG_LIBS="-lspdlog -lfmt".
SPDLOG_INCLUDE		?= /usr/local/include
SPDLOG_LIBDIR		?= /usr/local/lib
SPDLOG_CFLAGS		?= -DSPDLOG_COMPILED_LIB
SPDLOG_LIBS		?= -lspdlog
# toml++ (header-only, https://github.com/marzer/tomlplusplus):
# set TOMLPLUSPLUS_INCLUDE to the directory that contains toml++/toml.hpp.
TOMLPLUSPLUS_INCLUDE	?= /usr/local/include
# CLI11 (header-only, https://github.com/CLIUtils/CLI11):
# set CLI11_INCLUDE to the directory that contains CLI/CLI.hpp.
CLI11_INCLUDE		?= /usr/local/include
INCLUDE		= -Iinclude -I$(TASKFLOW_INCLUDE) -I$(SPDLOG_INCLUDE) $(SPDLOG_CFLAGS) -I$(TOMLPLUSPLUS_INCLUDE) -I$(CLI11_INCLUDE)
DEP_LDFLAGS	= -L$(SPDLOG_LIBDIR) $(SPDLOG_LIBS)

# CUDA code generation flags
GENCODE_SM35	:= -gencode arch=compute_35,code=sm_35 # Kepler
GENCODE_SM37	:= -gencode arch=compute_37,code=sm_37 # Kepler
GENCODE_SM50	:= -gencode arch=compute_50,code=sm_50 # Maxwell
GENCODE_SM52	:= -gencode arch=compute_52,code=sm_52 # Maxwell
GENCODE_SM53	:= -gencode arch=compute_53,code=sm_53 # Maxwell
GENCODE_SM60	:= -gencode arch=compute_60,code=sm_60 # Pascal
GENCODE_SM61	:= -gencode arch=compute_61,code=sm_61 # Pascal
GENCODE_SM70	:= -gencode arch=compute_70,code=sm_70 # Volta
GENCODE_SM75    := -gencode arch=compute_75,code=sm_75 # Turing
GENCODE_SM80    := -gencode arch=compute_80,code=sm_80 # Ampere A100
GENCODE_SM86    := -gencode arch=compute_86,code=sm_86 # Ampere RTX 30xx
GENCODE_FLAGS   := $(GENCODE_SM86)

ifeq ($(cache),off)
        NVCCFLAGS := $(INC) ${INCLUDE} -g -lineinfo -Xcompiler -O3 -lm --use_fast_math\
        --ptxas-options=-v -Xptxas -dlcm=cg $(GENCODE_FLAGS) -Xcompiler -fopenmp
else
        NVCCFLAGS := $(INC) ${INCLUDE} -g -lineinfo -Xcompiler -O3 -lm --use_fast_math\
        --ptxas-options=-v -lcuda -lcudart  -lcurand -lcufft -lcudadevrt -Xptxas -dlcm=cg $(GENCODE_FLAGS) -Xcompiler -fopenmp
endif

LIBJOBS := libastroaccelerate.a

all:	MAKE_OBJ_FOLDER ${LIBJOBS} ${COMPILEJOBS} ${EXAMPLES_FILES}

$(BUILD_DIR)%.o :	${SRC_DIR}%.cu
			@echo Compiling $@ ...
			nvcc $(NVCCFLAGS) -std=c++17 -c -o $@ $<

# Host code is C++20 because Taskflow 4 requires it.
$(BUILD_DIR)%.o :	${SRC_DIR}%.cpp
			@echo Compiling $@ ...
			nvcc $(NVCCFLAGS) -std=c++20 -c -o $@ $<

MAKE_OBJ_FOLDER :
			mkdir -p obj/

libastroaccelerate.a: ${OBJ_FILES}
			@echo Making static library libastroaccelerate.a
			ar rcs libastroaccelerate.a $(OBJ_FILES)

astro-accelerate: libastroaccelerate.a $(BUILD_DIR)aa_main.o
			nvcc -o astro-accelerate $(BUILD_DIR)aa_main.o $(OBJ_FILES) -L$(ASTROLIB_DIR) -lastroaccelerate $(DEP_LDFLAGS) -L${LIB} $(NVCCFLAGS)

examples_dedispersion: libastroaccelerate.a
			nvcc -o examples_dedispersion ./examples/src/dedispersion.cpp -L$(ASTROLIB_DIR) -lastroaccelerate $(DEP_LDFLAGS) -L${LIB} $(NVCCFLAGS)

examples_periodicity: libastroaccelerate.a
			nvcc -o examples_periodicity ./examples/src/periodicity.cpp -L$(ASTROLIB_DIR) -lastroaccelerate $(DEP_LDFLAGS) -L${LIB} $(NVCCFLAGS)

examples_dedispersion_and_analysis: libastroaccelerate.a
			nvcc -o examples_dedispersion_and_analysis ./examples/src/dedispersion_and_analysis.cpp -L$(ASTROLIB_DIR) -lastroaccelerate $(DEP_LDFLAGS) -L${LIB} $(NVCCFLAGS)

examples_filterbank_dedispersion: libastroaccelerate.a
			nvcc -o examples_filterbank_dedispersion ./examples/src/filterbank_dedispersion.cpp -L$(ASTROLIB_DIR) -lastroaccelerate $(DEP_LDFLAGS) -L${LIB} $(NVCCFLAGS)

clean:
	rm -f astro-accelerate *.a $(BUILD_DIR)*.o $(ASTROLIB_DIR)*.a $(EXAMPLES_FILES)
