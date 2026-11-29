Repository for Astro-Accelerate Code
====

Introduction
===
This documentation summarises the content of the Astro-Accelerate software.

Please also refer to the [wiki pages](https://github.com/AstroAccelerateOrg/astro-accelerate/blob/master/wiki/home.md).

Publications
===
If you use AstroAccelerate, please cite the code using the following DOI and the relevant papers:
* W. Armour, „AstroAccelerate". Zenodo, lis. 20, 2020. doi: [10.5281/zenodo.4282748](https://doi.org/10.5281/zenodo.1212487).

If you use de-dispersion please also cite:
* Novotný, J., Adámek, K., Clark, M. A., Giles, M., and Armour, W., “Accelerating Dedispersion Using Many-core Architectures”, *The Astrophysical Journal Supplement Series*, vol. 269, no. 1, IOP, 2023. doi:10.3847/1538-4365/acfef6. Accessible from: https://iopscience.iop.org/article/10.3847/1538-4365/acfef6.

If you use single-pulse detection please also cite:
* Adámek, K. and Armour, W., “Single-pulse Detection Algorithms for Real-time Fast Radio Burst Searches Using GPUs”, *The Astrophysical Journal Supplement Series*, vol. 247, no. 2, IOP, 2020. doi:10.3847/1538-4365/ab7994. Accessible from: https://iopscience.iop.org/article/10.3847/1538-4365/ab7994

If you use Fourier domain acceleration search please also cite:
* Dimoudi, S., Adamek, K., Thiagaraj, P., Ransom, S. M., Karastergiou, A., and Armour, W., “A GPU Implementation of the Correlation Technique for Real-time Fourier Domain Pulsar Acceleration Searches”, *The Astrophysical Journal Supplement Series*, vol. 239, no. 2, IOP, 2018. doi:10.3847/1538-4365/aabe88. Accessible from: https://iopscience.iop.org/article/10.3847/1538-4365/aabe88

Other:
* Armour, W., “A GPU-based Survey for Millisecond Radio Transients Using ARTEMIS”, in *Astronomical Data Analysis Software and Systems XXI*, 2012, vol. 461, p. 33. doi:10.48550/arXiv.1111.6399. Accessible from: https://aspbooks.org/custom/publications/paper/461-0033.html

Features
===
Astro-Accelerate is used for real-time astronomy data processing. Its features include:
* Acceleration Searching
* Zero DM
* RFI Mitigation

Python Interface
===
After following the steps below, consider using the Python interface.
An example is provided in the `python/` folder.
Configurating pipelines using the Python interface is otherwise identical to a settings file (described below).

Software Inputs and Outputs
===
The software input is a sample data file.
To process the data file, astro-accelerate makes use of a settings file in [TOML](https://toml.io) format.
Please see the section `Creating A Settings File` for instructions on how to create a settings file to process an input data file.
The software output is dependent on the choice of analysis component that is run.

Checking the Configuration of the Graphics Processing Unit (GPU) and Support for CUDA

In a terminal window, type

    nvidia-smi

The output will look similar to the following example
```
+-----------------------------------------------------------------------------+
| NVIDIA-SMI 375.20                 Driver Version: 375.20                    |
|-------------------------------+----------------------+----------------------+
| GPU  Name        Persistence-M| Bus-Id        Disp.A | Volatile Uncorr. ECC |
| Fan  Temp  Perf  Pwr:Usage/Cap|         Memory-Usage | GPU-Util  Compute M. |
|===============================+======================+======================|
|   0  Tesla P100-PCIE...  On   | 0000:02:00.0     Off |                    0 |
| N/A   32C    P0    26W / 250W |      0MiB / 16308MiB |      0%      Default |
+-------------------------------+----------------------+----------------------+
|   1  Tesla P100-PCIE...  On   | 0000:03:00.0     Off |                    0 |
| N/A   34C    P0    25W / 250W |      0MiB / 16308MiB |      0%      Default |
+-------------------------------+----------------------+----------------------+
                                                                              
+-----------------------------------------------------------------------------+
| Processes:                                                       GPU Memory |
|  GPU       PID  Type  Process name                               Usage      |
|=============================================================================|
|  No running processes found                                                 |
+-----------------------------------------------------------------------------+
```

If no output is shown, or if an error appears, then it may indicate that a GPU has not been detected,
or that the [CUDA toolkit](https://developer.nvidia.com/cuda-zone) is not properly installed.

Selecting the Graphics Processing Unit (GPU) in the case of a system with more than one GPU
===
If you have a multi-GPU system, you can select the card in the settings file

    [device]
    id = X

or on the command line with `--device X`, where `X` is a non-negative integer number which corresponds to the ID number of the GPU on your machine.

Software Pre-Requisites
===
CUDA: CUDA 11.0 or newer, CUDA 12.x recommended (see https://developer.nvidia.com/cuda-downloads). CUDA 13 no longer supports GPU architectures older than 7.5; use `-DCUDA_ARCH` to select supported architectures with CUDA 13.

C/C++ (version): Device code is compiled as C++17, host code as C++20.

Compiler: A host compiler supported by your CUDA version with C++20 and [OpenMP](https://www.openmp.org) support (for example GCC 10 or newer; compiler support for OpenMP can be found [here](https://www.openmp.org/resources/openmp-compilers-tools/)).

Build system: [CMake](https://cmake.org) 3.24 or newer (or [Meson](https://mesonbuild.com)).

Third-party libraries:

| Library | Version | Used for |
|---------|---------|----------|
| [Taskflow](https://github.com/taskflow/taskflow) | 4.1.0 | running the pipeline stages as a task graph |
| [spdlog](https://github.com/gabime/spdlog) | 1.17.0 | logging |
| [toml++](https://github.com/marzer/tomlplusplus) | 3.5.1 | reading settings files |
| [CLI11](https://github.com/CLIUtils/CLI11) | 2.7.2 | command line of the `astro-accelerate` executable |

The CMake build obtains these with [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) (see `cmake/Dependencies.cmake`); nothing has to be installed by hand. If CMake finds an installed package of the pinned version (for example from conda-forge: `conda install -c conda-forge taskflow spdlog tomlplusplus cli11`, or a system package manager), it is used; otherwise the pinned release is downloaded at configure time. Pass `-DCPM_DOWNLOAD_ALL=ON` to always download, and set `CPM_SOURCE_CACHE` to share downloads between build directories. The Meson build and the Makefile expect the libraries to be installed.

Creating A Settings File
===
Settings are written in [TOML](https://toml.io). Annotated examples are included in `input_files/` (`ska_test_file.toml` lists every setting). A short example:

```toml
[input]
file = "~/filterbank/ska-mid-b2.fil"   # ~ and environment variables are expanded

[dedispersion]
ranges = [
  { low = 0.0,   high = 150.0, step = 0.1, in_bin = 1, out_bin = 1 },
  { low = 150.0, high = 300.0, step = 0.2, in_bin = 1, out_bin = 1 },
  { low = 500.0, high = 900.0, step = 0.4, in_bin = 2, out_bin = 2 },
]

[analysis]
enabled = true
sigma_cutoff = 6.0

[fdas]
enabled = false
custom_fft = true
norm = true

[debug]
enabled = true
```

Settings that are left out keep their default value. Unknown settings, values of the wrong type and invalid DM ranges are reported as errors with the line number, so a misspelt setting cannot be silently ignored. `astro-accelerate --print-config <settings file>` prints the complete configuration, including defaults and command line overrides, without running the pipeline.

Each entry of `dedispersion.ranges` dedisperses from `low` to `high` in steps of `step` (pc/cm^3), with the input data downsampled in time by `in_bin` (e.g. 64 uS would be binned into 128 uS samples for `in_bin = 2`); `out_bin` is deprecated and should equal `in_bin`. For example, `{ low = 500.0, high = 900.0, step = 0.4, in_bin = 2 }` makes (900-500)/0.4 DM trials.

| Setting | Type | Description |
|---------|------|-------------|
| `input.file` | string | Input data file (SIGPROC filterbank). Can be replaced with `--file`. |
| `device.id` | integer | CUDA device. Can be replaced with `--device`. |
| `dedispersion.ranges` | array | DM ranges (required, see above). |
| `dedispersion.power` | number | Power used to compute the DM steps (default 2.0). |
| `dedispersion.zero_dm` | string | `"none"`, `"zero_dm"` or `"with_outliers"` (part of the RFI mitigation). |
| `dedispersion.input_normalization` | bool | Normalise the input data in time, per channel. |
| `dedispersion.output_normalization` | bool | Normalise the dedispersed data in DM, per time sample. |
| `dedispersion.bandpass_average` | bool | Set the zero-DM bandpass to the average of each channel. |
| `dedispersion.copy_to_host` | bool | Keep the dedispersed data in host memory. |
| `dedispersion.output_dmt` | bool | Write the dedispersed data to disk. |
| `dedispersion.dered` | bool | Deredden the DM trials for periodicity, FDAS and jerk search. |
| `dedispersion.failsafe` | bool | Failsafe dedispersion algorithm. |
| `rfi.host` | bool | Host RFI reduction of the input data (experimental). |
| `rfi.gpu` | bool | Old GPU RFI mitigation. |
| `analysis.enabled` | bool | Single pulse search; the output data are binary files which can be read in gnuplot and python. |
| `analysis.sigma_cutoff` | number | Signal-to-noise ratio cutoff of the single pulse search. |
| `analysis.max_boxcar_width_in_sec` | number | Maximum boxcar width. |
| `analysis.candidate_algorithm` | string | `"peak_find"` (default), `"threshold"` or `"peak_filtering"`. |
| `noise.sigma_constant` | number | Sigma used for outlier rejection in the noise estimation. |
| `noise.msd_baseline_noise` | bool | Outlier rejection in the noise estimation. |
| `periodicity.enabled` | bool | Search for periodic objects. |
| `periodicity.sigma_cutoff` | number | Signal-to-noise ratio cutoff (also used by the jerk search). |
| `periodicity.harmonics` | integer | Number of harmonics summed (default 32, also used by the jerk search). |
| `fdas.enabled` | bool | Fourier domain acceleration search. |
| `fdas.custom_fft` | bool | Use the custom FFT convolution. |
| `fdas.inbin` | bool | Interbinning of the complex output. |
| `fdas.norm` | bool | PRESTO block median normalisation (spectrum whitening). |
| `fdas.output_ffdot_plan` | bool | Write f-fdot planes to disk (needs a lot of space). |
| `fdas.output_list` | bool | Write FDAS candidates to disk. |
| `jerk.enabled` | bool | Jerk search. |
| `jerk.z_max`, `jerk.z_step`, `jerk.w_max`, `jerk.w_step` | number | Search range of the jerk search. |
| `debug.enabled` | bool | Detailed output. |
| `debug.analysis` | bool | Debug output of the single pulse search. |
| `debug.timelog_to_file` | bool | Write measured execution times to `time.log`. |

Input data files are by definition assumed to be formatted with 8-bit data.
Please contact Astro-Accelerate if you have input data that is not 8-bits let me know (development for support for this is in progress and we may be able to help).

Converting input files of earlier versions
=
Earlier versions read a plain text format (`range 0 150 0.1 1 1`, `sigma_cutoff 6`, keywords such as `analysis` on a line of their own, disabled with a leading `-`). This format is no longer read; such a file is recognised and reported with a pointer to the new format. The keywords correspond to the following settings:

| Former keyword | Setting |
|----------------|---------|
| `range low high step in out` | entry `{ low, high, step, in_bin = in, out_bin = out }` of `dedispersion.ranges` |
| `file`, `selected_card_id` | `input.file`, `device.id` |
| `power`, `failsafe`, `output_dmt`, `dered` | `dedispersion.power`, `.failsafe`, `.output_dmt`, `.dered` |
| `zero_dm`, `zero_dm_with_outliers` | `dedispersion.zero_dm = "zero_dm"` or `"with_outliers"` |
| `input_DDTR_normalization`, `output_DDTR_normalization` | `dedispersion.input_normalization`, `.output_normalization` |
| `set_bandpass_average`, `copy_ddtr_data_to_host` | `dedispersion.bandpass_average`, `.copy_to_host` |
| `rfi`, `oldrfi` | `rfi.host`, `rfi.gpu` |
| `analysis`, `sigma_cutoff`, `max_boxcar_width_in_sec` | `analysis.enabled`, `.sigma_cutoff`, `.max_boxcar_width_in_sec` |
| `threshold` | `analysis.candidate_algorithm = "threshold"` |
| `sigma_constant`, `baselinenoise` | `noise.sigma_constant`, `noise.msd_baseline_noise` |
| `periodicity`, `periodicity_sigma_cutoff`, `periodicity_harmonics` | `periodicity.enabled`, `.sigma_cutoff`, `.harmonics` |
| `acceleration`, `fdas_custom_fft`, `fdas_inbin`, `fdas_norm` | `fdas.enabled`, `.custom_fft`, `.inbin`, `.norm` |
| `output_ffdot_plan`, `output_fdas_list` | `fdas.output_ffdot_plan`, `fdas.output_list` |
| `acceleration_jerk`, `z_max`, `z_step`, `w_max`, `w_step` | `jerk.enabled`, `.z_max`, `.z_step`, `.w_max`, `.w_step` |
| `debug`, `analysis_debug` | `debug.enabled`, `debug.analysis` |
| `multi_file` | removed (it had no effect) |

Installation and Usage (Linux)
===
Step 1: Download the files
==
Obtain the Astro-Accelerate code by doing
    git clone https://github.com/AstroAccelerateOrg/astro-accelerate

Step 2: Compile
==
Ensure you have the correct environment and pre-requisites.
Set-up the environment (which will add CUDA to PATH and LD_LIBRARY_PATH)

    source setup.sh

`setup.sh` contains a hardcoded version number and a variable string to identify
whether the system is a 64-bit or 32-bit architecture. The user may need to edit
`setup.sh` to suit the CUDA version number, library paths, and the architecture number
in order to suit their needs. Users who already have all relevant CUDA paths configured
do not need to source setup.sh.

At this point, the user has a choice, they can either 1.) use the pre-configured Makefile
that comes with the repository by default, or they can 2.) configure the build system
themselves using CMake.

Note that in the case of using CMake, the Makefile that CMake
produces will overwrite the default Makefile if the build is performed
in source.

To run using the default Makefile, simply type

    make

The Makefile expects Taskflow, spdlog, toml++ and CLI11 to be installed in `/usr/local`. Otherwise pass their locations, for example for a conda environment

    make TASKFLOW_INCLUDE=$CONDA_PREFIX/include SPDLOG_INCLUDE=$CONDA_PREFIX/include \
         SPDLOG_LIBDIR=$CONDA_PREFIX/lib SPDLOG_LIBS="-lspdlog -lfmt" \
         TOMLPLUSPLUS_INCLUDE=$CONDA_PREFIX/include CLI11_INCLUDE=$CONDA_PREFIX/include

To configure the build system using CMake, create a `build` directory

    mkdir build

and then

    cd build/

run CMake

    cmake ../

The CUDA architecture can be specified with the `-DCUDA_ARCH` flag. For example, for architecture `7.0`, do

    cmake -DCUDA_ARCH="7.0" ../

Several architectures can be separated by semicolons (for example `-DCUDA_ARCH="7.5;8.6"`), `native` builds for the GPUs in the build machine, and the default `ALL` builds for architectures 5.0 to 9.0.

The software can then be compiled using the generated Makefile. To do so, simply type

    make

In both cases, the compilation process indicates which components are being compiled.
The result is an executable called

    astro-accelerate

in the directory from which the build was performed.
In the case of using the default Makefile,
the library is compiled as a static library called

    libastroaccelerate.a
    
against which the executable is linked.
In the case of using CMake to configure the build system, the library is compiled
as a shared object library called

    libastroaccelerate.so


against which the executable is linked.
In both cases, the library file will be located in the astro-accelerate build directory.

The user or developer may also with to run unit tests as part of the build. In this case, CMake should first be run with `-DENABLE_TESTS=ON` (the default is `OFF`) in order to enable the compilation of the tests, as follows

    cmake -DCUDA_ARCH="7.0" -DENABLE_TESTS=ON ../

The tests can then be run as follows

    make test

The test results will be printed to the console.
The test executables are located in a separate folder in the build directory and are separate from the main standalone executable, they do not form a part of the compiled library or standalone astro-accelerate executable.

Step 3: Run
==
Astro-Accelerate assumes its input is ready and compatible. To obtain compatible input, please follow the steps below. Please also ensure that the aforementioned environment variables have been set.

1. Run astro-accelerate using the format

        ./astro-accelerate /path/to/settings.toml

By default, the output of astro-accelerate will be located in the same directory in which astro-accelerate was executed.
A settings file is required in order to run astro-accelerate; examples are included in `input_files/`.
The command line offers further options (see `./astro-accelerate --help`):

| Option | Description |
|--------|-------------|
| `--file PATH`, `--device ID` | Replace `input.file` and `device.id` of the settings file. |
| `--log-level LEVEL` | Minimum level of logged messages: `dev_debug` (default), `debug`, `notice`, `warning` or `error`. |
| `--log-file PATH` | Also write all log messages to a file. |
| `-q`, `--quiet` | Only write warnings and errors to the console. |
| `--runner taskflow\|legacy` | Pipeline runner (default: the `AA_PIPELINE_RUNNER` environment variable, then `taskflow`). |
| `--dump-graph PATH` | Write the Taskflow task graph of the pipeline (GraphViz format). |
| `--print-config` | Print the complete settings in TOML format and exit. |
| `-V`, `--version` | Print the version. |

The executable exits with a non-zero status if the settings, the input data or the pipeline run fail.

Step 4: Results
==
To print results from the `analysis` and `periodicity` modules using gnuplot, use the following command

    splot "../path/to/output_file.dat" binary format="%f%f%f%f" u 1:2:3 palette
    
which will plot the raw output data as saved to disk.

Optimisations and Tuning
==
Astro-Accelerate comes with the facility to tune the software to the input that the user provides.
1. To do this, `cd` to the `scripts` directory.
Modify `profiling.sh`, changing the line that says

        ./astro-accelerate.sh ../input_files/ska_tune.toml

    to

        ./astro-accelerate.sh ../input_files/<your input file>

    where `<your input file>` must be replaced by the settings file.

3. The next step is to run the profiler tool that is provided in the repository

        ./profiling.sh

    This will create an optimised code for your search and GPU type.

4. Then, astro-accelerate can be run as usual by doing 

        ./astro-accelerate.sh ../input_files/<your input file>

    where `<your input file>` must be replaced by the path to the settings file as specified in the previous step.

Further Documentation
===
More detailed information can be found on the [Wiki page of the repository](https://github.com/AstroAccelerateOrg/astro-accelerate/wiki) and the [Astro-Accelerate webpage](http://www.oerc.ox.ac.uk/projects/astroaccelerate).

Using Astro-Accelerate as a library
===
Astro-accelerate can be compiled and linked against as a library. A good demonstration of the user interface is provided in `main.cpp`. For more advanced use cases, a good example boilerplate code is provided in `aa_pipeline_generic.cpp`.

The user interface is centred around the user requesting a series of components that the library will compute as a pipeline. The ordering of the pipeline components is determined by the library, however the user may create a series of pipelines to create their own custom ordering.

Return types are provided as a `boolean` to indicate whether a method was successful or not. When a method in the pipeline configuration process returns `false`, the pipeline will not run, and the user should revisit their settings.

When a method returns an object, then if the library cannot create a valid object, it will return an empty or trivial object. When an empty or trivial object is passed to the library at a later point, the relevant method will return `false`, or provide another empty or trivial object. Such a scenario prevents the astro-accelerate pipeline from running, in which case the user should revisit their settings. 

The user can read `.fil` files or provide a `std::vector<unsigned short>` or a raw pointer of type `unsigned short`, but must in either case provide a valid `aa_filterbank_metadata` object that matches a filterbank data file (sigproc format).

__User-side__
* Select components (*__dedispersion__*, *__rfi__*, *__zero_dm__*, *__threshold__*,…).
* Provide settings for the components (*__plan__*, *__strategy__*).
* Run the pipeline (*__run__*).

__Library-Side__
* Astro accelerate decides on the *__strategy__* and the component ordering.
* Data remain inside the pipeline until the end of the pipeline.
* Validate the user settings beforehand.
* All components adhere to the same programming idiom (*__plan__*, *__validate__*, *__strategy__*, *__validate__*, *__run__*).

Contact and Support
===
If you notice any errors or have suggestions,
please contact someone on the astro-accelerate team,
or file an issue or bug report on the repository.

Disclaimers and Licensing
===
A number of code files may be covered by different licences.
Please refer to these seperately.
Please also refer to the Astro-Accelerate licence file provided.

Copyright © 2018 Astro-Accelerate. All rights reserved.
