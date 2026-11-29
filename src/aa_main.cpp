/*! \mainpage AstroAccelerate
 *
 * \section intro_sec Introduction
 *
 * AstroAccelerate is a many core accelerated software package for processing
 * time domain radio-astronomy data.
 *
 * \section install_sec Usage Guide
 * Please refer to the README.md included in the repository for instructions on
 * how to use the standalone version of AstroAccelerate.
 *
 * Please refer to the MANUAL.md included in the repository for instructions on
 * how to use the AstroAccelerate API in your own code.
 *
 * Please refer to the Developers Guide in CONTRIBUTING.md for instructions on
 * how to develop and contribute to the repository.
 *
 * \section contact_sec Contact
 * Please see contact details in the repository and in COLLABORATORS.md.
 *
 */

#include <fstream>
#include <iostream>
#include <string>

#include <CLI/CLI.hpp>

#include "aa_config.hpp"
#include "aa_device_info.hpp"
#include "aa_params.hpp"
#include "aa_pipeline.hpp"
#include "aa_pipeline_api.hpp"
#include "aa_pipeline_wrapper_functions.hpp"
#include "aa_settings.hpp"
#include "aa_sigproc_input.hpp"

#include "aa_host_rfi.hpp"
#include "aa_log.hpp"

#include "aa_welcome_notice.hpp"

#ifdef ASTRO_ACCELERATE_VERSION_H_DEFINED
#include "aa_version.hpp"
#endif

using namespace astroaccelerate;

namespace {

/** \brief Options given on the command line. */
struct command_line {
  std::string settings_file;
  std::string log_level = "dev_debug";
  std::string log_file;
  bool        quiet = false;
  std::string runner;
  int         device = -1;
  std::string data_file;
  bool        print_config = false;
  std::string dump_graph_file;
};

std::string version_string() {
#ifdef ASTRO_ACCELERATE_VERSION_H_DEFINED
  return std::string("astro-accelerate ") + ASTRO_ACCELERATE_VERSION +
         " (git " + ASTRO_ACCELERATE_GIT_COMMIT_HASH + ")";
#else
  return "astro-accelerate (version unknown)";
#endif
}

/** \brief Define the command line interface. */
void add_options(CLI::App& app, command_line& cl) {
  app.add_option("settings",
                 cl.settings_file,
                 "Settings file in TOML format (see input_files/ for examples)")
      ->required()
      ->check(CLI::ExistingFile);

  app.set_version_flag("-V,--version", version_string());

  auto* logging = "Logging";
  app.add_option("--log-level",
                 cl.log_level,
                 "Minimum level of the messages that are logged")
      ->check(
          CLI::IsMember({"dev_debug", "debug", "notice", "warning", "error"},
                        CLI::ignore_case))
      ->capture_default_str()
      ->group(logging);
  app.add_option("--log-file",
                 cl.log_file,
                 "Also write all log messages to this file (appended)")
      ->group(logging);
  app.add_flag("-q,--quiet",
               cl.quiet,
               "Only write warnings and errors to the console")
      ->group(logging);

  auto* overrides = "Overrides of the settings file";
  app.add_option(
         "--file", cl.data_file, "Input data file (replaces input.file)")
      ->check(CLI::ExistingFile)
      ->group(overrides);
  app.add_option("--device", cl.device, "CUDA device id (replaces device.id)")
      ->check(CLI::NonNegativeNumber)
      ->group(overrides);

  auto* pipeline = "Pipeline";
  app.add_option("--runner",
                 cl.runner,
                 "Pipeline runner: taskflow (default) or the sequential "
                 "legacy runner. Defaults to the AA_PIPELINE_RUNNER "
                 "environment variable if set")
      ->check(CLI::IsMember({"taskflow", "legacy"}))
      ->group(pipeline);
  app.add_option("--dump-graph",
                 cl.dump_graph_file,
                 "Write the Taskflow task graph of the pipeline to this file "
                 "(GraphViz format)")
      ->group(pipeline);
  app.add_flag("--print-config",
               cl.print_config,
               "Print the complete settings, including defaults, in TOML "
               "format and exit")
      ->group(pipeline);
}

/** \brief Configure the logging facility from the command line. */
bool setup_logging(const command_line& cl) {
  log_level level = log_level::dev_debug;
  log_level_from_string(cl.log_level, level); // validated by CLI11
  set_log_level(level);
  set_log_quiet(cl.quiet);
  if(!cl.log_file.empty() && !set_log_file(cl.log_file)) {
    std::cerr << "Cannot open log file \"" << cl.log_file << "\"" << std::endl;
    return false;
  }
  return true;
}

/** \brief --print-config: read the settings, apply overrides and print. */
int print_config(const command_line& cl) {
  aa_settings settings;
  settings.flags.set_standalone_defaults();
  std::string error;
  if(!aa_read_settings_file(cl.settings_file, settings, error)) {
    std::cerr << error << std::endl;
    return 1;
  }
  if(!cl.data_file.empty())
    settings.data_file = cl.data_file;
  if(cl.device >= 0)
    settings.flags.selected_card_id = cl.device;
  std::cout << aa_settings_to_toml(settings);
  return 0;
}

} // namespace

int main(int argc, char* argv[]) {
  CLI::App app{"AstroAccelerate: GPU accelerated processing of time-domain "
               "radio astronomy data (dedispersion, single pulse, periodicity "
               "and acceleration searches).",
               "astro-accelerate"};
  command_line cl;
  add_options(app, cl);
  CLI11_PARSE(app, argc, argv);

  if(cl.print_config)
    return print_config(cl);
  if(!setup_logging(cl))
    return 1;

  welcome_notice();
  aa_config cli_configuration(cl.settings_file, cl.data_file);

  aa_ddtr_plan ddtr_plan;
  std::string  file_path;
  // Settings read from the settings file (sigma cutoff, card id, host RFI,
  // ...).
  // TODO: options such as rfi belong in pipeline_options.
  aa_config_flags user_flags;
  // Component options of the pipeline, e.g. zero_dm, output_dmt.
  aa_pipeline::pipeline_option pipeline_options;
  // Read the settings file. setup() fills ddtr_plan, user_flags,
  // pipeline_options and file_path, and returns the requested components.
  // TODO: return the results instead of filling reference arguments.
  aa_pipeline::pipeline pipeline = cli_configuration.setup(
      ddtr_plan, user_flags, pipeline_options, file_path);
  if(pipeline.count(aa_pipeline::component::empty) > 0) {
    LOG(log_level::error, "The settings could not be used.");
    return 1;
  }
  if(cl.device >= 0)
    user_flags.selected_card_id = cl.device;

  LOG(log_level::notice, "File path " + file_path);
  LOG(log_level::notice, "-----------------------------------");
  LOG(log_level::notice, "Pipeline components:");
  for(auto const i : pipeline) {
    LOG(log_level::notice, "    " + component_name(i));
  }
  LOG(log_level::notice, "Component options:");
  for(auto const i : pipeline_options) {
    LOG(log_level::notice, "    " + component_option_description(i));
  }
  LOG(log_level::notice, "-----------------------------------");

  aa_sigproc_input       filterbank_datafile(file_path.c_str());
  aa_filterbank_metadata filterbank_metadata =
      filterbank_datafile.read_metadata();

  if(!filterbank_datafile.read_signal()) {
    LOG(log_level::error, "Could not read telescope data.");
    return 1;
  }

  // Select card
  int            device = user_flags.selected_card_id;
  aa_device_info selected_device(device);

  // Host RFI reduction on the input data.
  // TODO: make this a pipeline component option.
  if(user_flags.rfi == 1) {
    LOG(log_level::notice,
        "Performing host RFI reduction. This feature is experimental.");
    rfi(filterbank_metadata.nsamples(),
        filterbank_metadata.nchans(),
        filterbank_datafile.input_buffer_modifiable());
  }

  // The pipeline API owns the plans and strategies of all requested
  // components and runs the pipeline. The input data is not copied.
  aa_pipeline_api<unsigned short> pipeline_manager(
      pipeline, // list of components
      pipeline_options,
      filterbank_metadata,
      filterbank_datafile.input_buffer().data(),
      selected_device);

  // TODO: MSD baseline noise belongs in a candidate selection component.
  bool msd_baseline_noise = false;
  if(pipeline_options.find(aa_pipeline::component_option::msd_baseline_noise) !=
     pipeline_options.end()) {
    msd_baseline_noise = true;
  }

  ddtr_plan.set_enable_msd_baseline_noise(msd_baseline_noise);

  // A custom bandpass for zero-DM filtering can be supplied with
  // ddtr_plan.bind_bandpass_normalization(data, nchans); otherwise a default
  // bandpass is used.

  if(pipeline_manager.bind(ddtr_plan)) {
    LOG(log_level::notice, "ddtr_plan bound successfully.");
  }
  else {
    LOG(log_level::error, "Could not bind ddtr_plan.");
  }

  // Candidate selection for single pulse search.
  // TODO: move into an independent candidate selection component.
  aa_analysis_plan::selectable_candidate_algorithm candidate_algorithm =
      aa_analysis_plan::selectable_candidate_algorithm::peak_find;
  if(user_flags.candidate_algorithm == 1) {
    candidate_algorithm =
        aa_analysis_plan::selectable_candidate_algorithm::threshold;
  }
  else if(user_flags.candidate_algorithm == 2) {
    candidate_algorithm =
        aa_analysis_plan::selectable_candidate_algorithm::peak_filtering;
  }

  if(pipeline.find(aa_pipeline::component::analysis) != pipeline.end()) {
    aa_analysis_plan analysis_plan(pipeline_manager.ddtr_strategy(),
                                   user_flags.sigma_cutoff,
                                   user_flags.sigma_constant,
                                   user_flags.max_boxcar_width_in_sec,
                                   candidate_algorithm,
                                   msd_baseline_noise);
    if(pipeline_manager.bind(analysis_plan)) {
      LOG(log_level::notice, "analysis_plan bound successfully.");
    }
    else {
      LOG(log_level::error, "Could not bind analysis_plan.");
    }
  }

  if(pipeline.find(aa_pipeline::component::periodicity) != pipeline.end()) {
    // Fixed periodicity settings.
    // TODO: read these from the input file through aa_config.
    int                 harmonic_sum_algorithm            = 1; // Greedy
    bool                enable_scalloping_loss_mitigation = false;
    bool                enable_interbinning               = true;
    bool                enable_spectrum_whitening         = true;
    aa_periodicity_plan periodicity_plan(pipeline_manager.ddtr_strategy(),
                                         user_flags.periodicity_sigma_cutoff,
                                         msd_baseline_noise,
                                         user_flags.sigma_constant,
                                         user_flags.periodicity_nHarmonics,
                                         harmonic_sum_algorithm,
                                         user_flags.candidate_algorithm,
                                         enable_scalloping_loss_mitigation,
                                         enable_interbinning,
                                         enable_spectrum_whitening);
    pipeline_manager.bind(periodicity_plan);
  }

  if(pipeline.find(aa_pipeline::component::fdas) != pipeline.end()) {
    aa_fdas_plan fdas_plan(
        user_flags.sigma_cutoff, user_flags.sigma_constant, msd_baseline_noise);
    pipeline_manager.bind(fdas_plan);
  }

  if(pipeline.find(aa_pipeline::component::jerk) != pipeline.end()) {
    bool   high_precision_filters        = false;
    bool   interbinning                  = false;
    bool   always_choose_next_power_of_2 = false;
    bool   spectrum_whitening            = false;
    size_t free_mem, total_mem;
    cudaMemGetInfo(&free_mem, &total_mem);
    free_mem = free_mem * 0.90;
    aa_jerk_plan jerk_plan(
        pipeline_manager.ddtr_strategy().nProcessedTimesamples(),
        pipeline_manager.ddtr_strategy().max_ndms(),
        free_mem,
        user_flags.z_max,
        user_flags.z_step,
        user_flags.w_max,
        user_flags.w_step,
        interbinning,
        high_precision_filters,
        user_flags.periodicity_sigma_cutoff,
        user_flags.periodicity_nHarmonics,
        msd_baseline_noise,
        user_flags.sigma_constant,
        always_choose_next_power_of_2,
        spectrum_whitening);
    pipeline_manager.bind(jerk_plan);
  }

  for(size_t i = 0; i < ddtr_plan.range(); i++) {
    LOG(log_level::dev_debug,
        std::to_string(ddtr_plan.user_dm(i).low) + " " +
            std::to_string(ddtr_plan.user_dm(i).high) + " " +
            std::to_string(ddtr_plan.user_dm(i).step) + " " +
            std::to_string(ddtr_plan.user_dm(i).inBin) + " " +
            std::to_string(ddtr_plan.user_dm(i).outBin));
  }

  // Select the runner; without --runner, ready() honours the
  // AA_PIPELINE_RUNNER environment variable and defaults to Taskflow.
  if(cl.runner == "taskflow") {
    pipeline_manager.set_runner(aa_pipeline_runner_type::taskflow);
  }
  else if(cl.runner == "legacy") {
    pipeline_manager.set_runner(aa_pipeline_runner_type::legacy);
  }

  // Check that all plans were bound and all strategies are valid. ready() also
  // creates the pipeline runner.
  if(pipeline_manager.ready()) {
    LOG(log_level::notice, "Pipeline is ready.");
  }
  else {
    LOG(log_level::notice, "Pipeline is not ready.");
  }

  if(!cl.dump_graph_file.empty()) {
    std::ofstream graph(cl.dump_graph_file);
    if(graph && pipeline_manager.dump_graph(graph)) {
      LOG(log_level::notice, "Task graph written to " + cl.dump_graph_file);
    }
    else {
      LOG(log_level::warning,
          "Could not write the task graph to " + cl.dump_graph_file +
              " (it is only available for the Taskflow runner).");
    }
  }

  // Run the whole pipeline. With the default runner all stages are executed
  // as a single Taskflow task graph; ready() logs which runner was selected.
  bool success = pipeline_manager.run();
  if(success) {
    LOG(log_level::notice, "The pipeline finished successfully.");
    if(pipeline.find(aa_pipeline::component::periodicity) != pipeline.end()) {
      LOG(log_level::notice, "Writing periodicity candidates to disk.");
      pipeline_manager.Write_to_disk_PSR_candidates("global_periods.dat");
      pipeline_manager.Write_to_disk_PSR_interbin_candidates(
          "global_interbin.dat");
    }
  }
  else {
    LOG(log_level::error, "The pipeline could not start or had errors.");
  }

  LOG(log_level::notice, "Finished.");
  return success ? 0 : 1;
}

// TODO: rename 'pipeline' to 'pipeline_components'
