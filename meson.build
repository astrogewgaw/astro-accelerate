# Meson build script for pacer imager
project('astroaccelerate', 'cpp', 'cuda', 
        version: '1.3.1')

# Basic setup -- We should be able to just add
#    default_options: ['debug=true', 'cpp_std=c++20']
# to the project() call, but nvcc does not appear to get these passed on.
# Host code is C++20 because Taskflow 4 requires it; device code stays at C++17.
buildtype = 'debug'
add_project_arguments(['-g', '-std=c++20'], language : ['cpp'])
add_project_arguments(['-g', '-std=c++17'], language : ['cuda'])


# Load list of files to compile into shared object
# Note: Meson does not allow * wildcard (deliberately)
# Instead, we use file generated from command: ls src/*.cpp > meson_srclist.txt
fs = import('fs') 
srcs = fs.read('meson_srclist.txt').strip().split('\n')

# Dependencies: CUDA
cuda_dep = dependency('cuda', version : '>=11', modules : ['cudart', 'cufft', 'curand'])
openmp_dep = dependency('openmp')
taskflow_dep = dependency('Taskflow', version : '>=4.0', method : 'cmake')
spdlog_dep = dependency('spdlog', version : '>=1.17.0')
tomlplusplus_dep = dependency('tomlplusplus', version : '>=3.5.1')
cli11_dep = dependency('CLI11', version : '>=2.7.2')

# Build library (libastroaccelerate)
astroac_lib = library('astroaccelerate', srcs,              
                     include_directories: ['src', 'include'],
                     dependencies: [cuda_dep, openmp_dep, taskflow_dep, spdlog_dep, tomlplusplus_dep],
                     install: true
                    )
                    
# Build executable (astro-accelerate)
astroac_exe = executable('astro-accelerate', 'src/aa_main.cpp',
                include_directories: ['src', 'include'],
                # spdlog is used by the library only; listed so that its
                # location is known when linking against the library.
                dependencies: [cuda_dep, openmp_dep, taskflow_dep, spdlog_dep, cli11_dep],
                link_with: astroac_lib,
                install: true
                )

# Create pkg-config file
pkgconfig = import('pkgconfig')
pkgconfig.generate(
    astroac_lib,
    description: 'AstroAccelerate is a many-core accelerated software package for processing time-domain radio-astronomy data.',
)

# Subdirectories 
subdir('examples')
subdir('include')