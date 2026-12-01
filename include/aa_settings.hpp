#ifndef ASTRO_ACCELERATE_AA_SETTINGS_HPP
#define ASTRO_ACCELERATE_AA_SETTINGS_HPP

#include <string>
#include <vector>

#include "aa_ddtr_plan.hpp"
#include "aa_params.hpp"
#include "aa_pipeline.hpp"

/**
 * \file aa_settings.hpp
 * \brief Settings files of the standalone executable.
 *
 * \details Settings are written in TOML (https://toml.io) and read with
 * toml++ (https://github.com/marzer/tomlplusplus), which is only used in
 * src/aa_settings.cpp. See the .toml files in input_files/ for annotated
 * examples and
 * MANUAL.md for the list of settings. Unknown keys and values of the wrong
 * type are reported as errors.
 */

namespace astroaccelerate {

/** \class aa_config_flags
 * \brief Settings of the standalone executable that are not part of a plan.
 */
class aa_config_flags
{
public:
  float power;          /**< Power setting. */
  float sigma_cutoff;   /**< Sigma threshold for candidate selection. */
  float sigma_constant; /**< Sigma cutoff for outlier rejection. */
  float max_boxcar_width_in_sec;  /**< Boxcar width in seconds setting. */
  float periodicity_sigma_cutoff; /**< Periodicity sigma cutoff setting. */
  float z_max;
  float z_step;
  float w_max;
  float w_step;

  int multi_file;          /**< Multi file setting. Deprecated and unused. */
  int output_dmt;          /**< Enables or disables ddtr output to disk. */
  int nRanges;             /**< Number of user selected dm ranges. */
  int candidate_algorithm; /**< Candidate algorithm for analysis: 0 peak find,
                              1 threshold, 2 peak filtering. */
  int nb_selected_dm;      /**< Legacy duplicate of nRanges. */
  int failsafe; /**< Flag to select the failsafe algorithm for dedispersion. */
  int periodicity_nHarmonics; /**< Number of harmonics setting for periodicity.
                               */
  int  selected_card_id;      /**< Selected card id on this machine. */
  int  dered;                 /** Enable deredning. */
  bool rfi; /**< Enable (true) or disable (false) host RFI reduction of the
               input data. */
  std::vector<aa_pipeline::debug>
      user_debug; /**< std::vector of debug flags. */

  void init() {
    power                    = 0.0;
    sigma_cutoff             = 0.0;
    sigma_constant           = 0.0;
    max_boxcar_width_in_sec  = 0.0;
    periodicity_sigma_cutoff = 0.0;

    z_max  = 0.0;
    z_step = 0.0;
    w_max  = 0.0;
    w_step = 0.0;

    multi_file             = 0;
    output_dmt             = 0;
    nRanges                = 0;
    candidate_algorithm    = 0;
    nb_selected_dm         = 0;
    failsafe               = 0;
    periodicity_nHarmonics = 0;
    selected_card_id       = 0;
    dered                  = 0;
    rfi                    = false;
    user_debug             = std::vector<aa_pipeline::debug>();
  }

  /** \brief Set the defaults used by the standalone executable. */
  void set_standalone_defaults() {
    init();
    power                  = 2.0;
    periodicity_nHarmonics = 32;
    selected_card_id       = CARD;
  }

  aa_config_flags() { init(); }
};

/**
 * \struct aa_settings
 * \brief Everything read from a settings file.
 */
struct aa_settings {
  aa_ddtr_plan          ddtr_plan;      /**< DM ranges and power. */
  aa_config_flags       flags;          /**< Other settings. */
  aa_pipeline::pipeline pipeline;       /**< Requested components; always
                                           contains dedispersion. */
  aa_pipeline::pipeline_option options; /**< Requested component options. */
  std::string data_file; /**< Input data file, with ~ and variables expanded;
                            empty if not given. */
};

/**
 * \brief Parse settings from a string in TOML format.
 * \details Values that are not given keep the value they have in settings, so
 * settings.flags can be used to supply defaults. source_name is used in error
 * messages.
 * \returns false on error; error then describes all problems found.
 */
bool aa_parse_settings(const std::string& toml_text,
                       const std::string& source_name,
                       aa_settings&       settings,
                       std::string&       error);

/** \brief Read settings from a TOML file, see aa_parse_settings(). */
bool aa_read_settings_file(const std::string& path,
                           aa_settings&       settings,
                           std::string&       error);

/**
 * \brief Write settings in the TOML format read by aa_parse_settings().
 * \details All settings are written, including defaults, so the output
 * documents the complete configuration of a run.
 */
std::string aa_settings_to_toml(const aa_settings& settings);

/**
 * \brief Expand ~ and environment variables in a path (without command
 * substitution).
 * \returns false if the path could not be expanded.
 */
bool aa_expand_path(const std::string& path, std::string& expanded);

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_SETTINGS_HPP
