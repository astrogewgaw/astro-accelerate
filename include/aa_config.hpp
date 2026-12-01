#ifndef ASTRO_ACCELERATE_AA_CONFIG_HPP
#define ASTRO_ACCELERATE_AA_CONFIG_HPP

#include <stdio.h>
#include <string>
#include <vector>

#include "aa_ddtr_plan.hpp"
#include "aa_log.hpp"
#include "aa_permitted_pipelines.hpp"
#include "aa_pipeline.hpp"
#include "aa_settings.hpp"

namespace astroaccelerate {

/** \struct aa_command_line_arguments
 * \brief A struct to contain a std::vector of command line argument strings.
 * \deprecated The command line is parsed by the standalone executable
 * (src/aa_main.cpp); use the aa_config constructor that takes the path of a
 * settings file instead.
 */
struct aa_command_line_arguments {
  std::vector<std::string> input;
};

/**
 * \class aa_config aa_config.hpp "include/aa_config.hpp"
 * \brief Class to set up configuration flags.
 * \brief The configuration can be defined by a library user.
 * \brief Or, it can be configured from a settings file (TOML, see
 * aa_settings.hpp).
 * \details A configuration is required in order to construct a pipeline object.
 * \details The pipeline object is described in aa_pipeline.
 * \author Cees Carels.
 * \date 5 November 2018.
 */
class aa_config
{
protected:
  bool configure_from_file; // Boolean flag to indicate on construction whether
                            // a settings file will be used for configuration.
  std::string m_settings_file;      // Path to the settings file.
  std::string m_data_file_override; // Data file that replaces input.file.
  aa_pipeline::pipeline
      m_pipeline; // The pipeline object that is configured by an instance of
                  // this class using a settings file.
  aa_pipeline::pipeline_option
                  m_pipeline_options; // The pipeline settings configured by an
                                      // instance of this class.
  aa_config_flags flg;                // Configuration flags
  aa_ddtr_plan    m_ddtr_plan;        // The ddtr_plan that is configured by an
                               // instance of this class using a settings file.
  std::string     fpath; // Path to the input data file.

  /** \brief Reads the settings file.
   * \details Sets the user flags, pipeline components, pipeline details and
   * the data file, and checks that the data file can be opened.
   * \warning The pipeline always contains aa_pipeline::component::dedispersion
   * because the standalone always performs dedispersion.
   */
  bool get_user_input() {
    aa_settings settings;
    settings.flags = flg;
    std::string error;
    if(!aa_read_settings_file(m_settings_file, settings, error)) {
      LOG(log_level::error, "Invalid settings file:\n" + error);
      return false;
    }

    if(!m_data_file_override.empty()) {
      if(!aa_expand_path(m_data_file_override, settings.data_file)) {
        LOG(log_level::error,
            "Could not expand data file \"" + m_data_file_override + "\"");
        return false;
      }
    }
    if(settings.data_file.empty()) {
      LOG(log_level::error,
          "No input data file given (set input.file in the settings file).");
      return false;
    }
    FILE* fp = fopen(settings.data_file.c_str(), "rb");
    if(fp == NULL) {
      LOG(log_level::error, "Invalid data file \"" + settings.data_file + "\"");
      return false;
    }
    fclose(fp);

    m_ddtr_plan        = settings.ddtr_plan;
    flg                = settings.flags;
    m_pipeline         = settings.pipeline;
    m_pipeline_options = settings.options;
    fpath              = settings.data_file;
    return true;
  }

public:
  /** \brief Constructor for aa_config to configure from a settings file.
   * \details data_file_override, if not empty, replaces input.file of the
   * settings file.
   * \details If using AstroAccelerate as a library user, then use the other
   * constructor of the aa_config class or configure the plans directly.
   */
  explicit aa_config(const std::string& settings_file,
                     const std::string& data_file_override = "") :
      configure_from_file(true),
      m_settings_file(settings_file),
      m_data_file_override(data_file_override) {
    flg.set_standalone_defaults();
  }

  /** \brief Constructor for aa_config to configure from a settings file given
   * as the first command line argument.
   * \deprecated Use aa_config(const std::string&, const std::string&).
   */
  explicit aa_config(const aa_command_line_arguments& cli_input) :
      configure_from_file(true) {
    if(cli_input.input.size() > 1)
      m_settings_file = cli_input.input[1];
    flg.set_standalone_defaults();
  }

  /** \brief Constructor for aa_config to configure via a user requested
   * aa_pipeline::pipeline object.
   * \details The aa_pipeline::pipeline object contains the user requested
   * pipeline component to be run.
   * \details Use this constructor when using AstroAccelerate as a library user.
   */
  aa_config(aa_pipeline::pipeline& user_pipeline) :
      configure_from_file(false), m_pipeline(user_pipeline) {
    flg.set_standalone_defaults();
  }

  /** \brief Overloaded function that simplifies the setup method.
   * \details A library user can check the validity of a pipeline by creating a
   * new aa_config object as a library user, and calling this method.
   * \details Alternatively, the library user can choose not to use aa_config at
   * all.
   * \returns A pipeline object that is either valid or empty if it is not
   * valid.
   */
  const aa_pipeline::pipeline setup() {
    return setup(m_ddtr_plan, flg, m_pipeline_options, fpath);
  }

  /** \brief Sets up the pipeline flags and ddtr_plan.
   * \details This method is useful mainly for the standalone code, since
   * library users can configure the supplied parameters themselves.
   * \details If the aa_config object was constructed from a settings file, the
   * file is read and the provided plan, flags, options and data file path are
   * set.
   * \details If the aa_config object was constructed without a settings file,
   * then this method only checks whether the supplied pipeline is valid.
   * \returns A pipeline object that is either valid or empty if it is not
   * valid.
   */
  const aa_pipeline::pipeline
  setup(aa_ddtr_plan&                 ddtr_plan,
        aa_config_flags&              user_flags,
        aa_pipeline::pipeline_option& pipeline_options,
        std::string&                  file_path) {
    const aa_pipeline::pipeline empty = {aa_pipeline::component::empty};
    if(configure_from_file && !get_user_input()) {
      return empty;
    }
    if(!aa_permitted_pipelines::is_permitted(m_pipeline)) {
      LOG(log_level::error, "Pipeline configuration is unknown.");
      return empty;
    }
    if(configure_from_file) {
      ddtr_plan        = m_ddtr_plan;
      file_path        = fpath;
      user_flags       = flg;
      pipeline_options = m_pipeline_options;
    }
    return m_pipeline;
  }
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_CONFIG_HPP
