#ifndef ASTRO_ACCELERATE_AA_PIPELINE_CONTEXT_HPP
#define ASTRO_ACCELERATE_AA_PIPELINE_CONTEXT_HPP

#define PIPELINE_ERROR_NO_ERROR 0
#define PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL 1
#define PIPELINE_ERROR_SPDT_GPU_MEMORY_FAIL 2
#define PIPELINE_ERROR_HOST_MEMORY_FAIL 3
#define PIPELINE_ERROR_GPU_FREE_MEMORY_FAIL 4
#define PIPELINE_ERROR_GENERAL_GPU_ERROR 5
#define PIPELINE_ERROR_ZERO_DM 6
#define PIPELINE_ERROR_CORNER_TURN 7
#define PIPELINE_ERROR_RFI 8
#define PIPELINE_ERROR_BINNING 9
#define PIPELINE_ERROR_DEDISPERSION 10
#define PIPELINE_ERROR_COPY_TO_HOST 11
#define PIPELINE_ERROR_COPY_TO_DEVICE 12
#define PIPELINE_ERROR_SPDT_ERROR 13

#include <cstddef>
#include <vector>

#include "aa_analysis_strategy.hpp"
#include "aa_ddtr_strategy.hpp"
#include "aa_fdas_strategy.hpp"
#include "aa_gpu_timer.hpp"
#include "aa_jerk_strategy.hpp"
#include "aa_periodicity_candidates.hpp"
#include "aa_periodicity_strategy.hpp"
#include "aa_pipeline.hpp"
#include "aa_timelog.hpp"

namespace astroaccelerate {

/**
 * \struct aa_pipeline_context
 * \brief State shared by all stages of the pipeline (see
 * aa_pipeline_stages.hpp).
 * \details The context owns the strategies, the device and host buffers, the
 * loop cursors and the error state of one pipeline run. Runners (the
 * sequential aa_permitted_pipelines_generic and the Taskflow based
 * aa_taskflow_pipeline) only decide in which order the stages operate on the
 * context.
 * \author AstroAccelerate team.
 */
struct aa_pipeline_context {
  aa_pipeline_context(const aa_pipeline::pipeline&        pipeline_components,
                      const aa_pipeline::pipeline_option& pipeline_options,
                      const aa_ddtr_strategy&             ddtr_strategy,
                      const aa_analysis_strategy&         analysis_strategy,
                      const aa_periodicity_strategy&      periodicity_strategy,
                      const aa_fdas_strategy&             fdas_strategy,
                      const aa_jerk_strategy&             jerk_strategy,
                      const bool&                 fdas_enable_custom_fft,
                      const bool&                 fdas_enable_inbin,
                      const bool&                 fdas_enable_norm,
                      const bool&                 fdas_enable_output_ffdot_plan,
                      const bool&                 fdas_enable_output_list,
                      unsigned short const* const input_buffer) :
      m_pipeline_components(pipeline_components),
      m_pipeline_options(pipeline_options),
      m_ddtr_strategy(ddtr_strategy),
      m_analysis_strategy(analysis_strategy),
      m_periodicity_strategy(periodicity_strategy),
      m_fdas_strategy(fdas_strategy),
      m_jerk_strategy(jerk_strategy),
      m_input_buffer(input_buffer),
      m_fdas_enable_custom_fft(fdas_enable_custom_fft),
      m_fdas_enable_inbin(fdas_enable_inbin),
      m_fdas_enable_norm(fdas_enable_norm),
      m_fdas_enable_output_ffdot_plan(fdas_enable_output_ffdot_plan),
      m_fdas_enable_output_list(fdas_enable_output_list) {}

  aa_pipeline_context(const aa_pipeline_context&)            = delete;
  aa_pipeline_context& operator=(const aa_pipeline_context&) = delete;

  /** \brief Returns true if a component option was requested. */
  bool has_option(const aa_pipeline::component_option option) const {
    return m_pipeline_options.find(option) != m_pipeline_options.end();
  }

  /** \brief Returns true if no stage has reported an error. */
  bool ok() const { return pipeline_error == PIPELINE_ERROR_NO_ERROR; }

  /** \brief Returns true when all time chunks and DM ranges have been
   * processed. */
  bool ddtr_done() const { return current_time_chunk >= num_tchunks; }

  //--------------------------------------------------------------->
  // Configuration
  const aa_pipeline::pipeline
      m_pipeline_components; /** The user requested pipeline that was bound to
                                the aa_pipeline_api instance on construction. */
  const aa_pipeline::pipeline_option
      m_pipeline_options; /** The user requested pipeline details containing
                             component options for the aa_pipeline_api instance.
                           */
  aa_ddtr_strategy        m_ddtr_strategy;
  aa_analysis_strategy    m_analysis_strategy;
  aa_periodicity_strategy m_periodicity_strategy;
  aa_fdas_strategy        m_fdas_strategy;
  aa_jerk_strategy        m_jerk_strategy;

  unsigned short const* const m_input_buffer;

  // fdas acceleration search settings
  bool m_fdas_enable_custom_fft;
  bool m_fdas_enable_inbin;
  bool m_fdas_enable_norm;
  bool m_fdas_enable_output_ffdot_plan;
  bool m_fdas_enable_output_list;

  // Pipeline flags
  bool do_dedispersion           = false;
  bool do_single_pulse_detection = false;
  bool do_periodicity_search     = false;
  bool do_fdas                   = false;
  bool do_jerk                   = false;
  bool do_copy_DDTR_data_to_host = false;

  //---------------------------------------------------------------> DDTR
  // parameters
  // t_processed[range][chunk]; t_processed points into t_processed_rows, which
  // points into t_processed_storage, so existing int** interfaces can be used.
  std::vector<std::vector<int>> t_processed_storage;
  std::vector<int*>             t_processed_rows;
  int**                         t_processed = NULL;

  int                num_tchunks = 0;
  std::vector<float> dm_shifts;
  float*             dmshifts          = NULL;
  int                maxshift          = 0;
  int                max_ndms          = 0;
  int                nchans            = 0;
  int                nbits             = 0;
  int                failsafe          = 0;
  long int           inc               = 0;
  float              tsamp             = 0;
  float              tsamp_original    = 0;
  int                maxshift_original = 0;
  int                nRanges           = 0;
  float              tstart_local      = 0;
  int                oldBin            = 1;
  int                pipeline_error    = PIPELINE_ERROR_NO_ERROR;

  std::vector<float> dm_low;
  std::vector<float> dm_high;
  std::vector<float> dm_step;
  std::vector<int>   inBin;

  //---------------------------------------------------------------> Buffers
  unsigned short* d_DDTR_input             = NULL;
  float*          d_DDTR_output            = NULL;
  float*          d_dm_shifts              = NULL;
  float*          d_bandpass_normalization = NULL;
  float***        m_output_buffer          = NULL;

  float*  m_d_MSD_workarea     = NULL;
  float*  m_d_MSD_interpolated = NULL;
  ushort* m_d_SPDT_output_taps = NULL;

  // single pulse detection output candidates
  unsigned int* h_SPD_candidate_list_DM  = NULL;
  unsigned int* h_SPD_candidate_list_TS  = NULL;
  float*        h_SPD_candidate_list_SNR = NULL;
  unsigned int* h_SPD_candidate_list_BW  = NULL;
  size_t        SPD_max_peak_size        = 0;
  size_t        SPD_nCandidates          = 0;

  // periodicity search output candidates
  aa_periodicity_candidates c_PSR_power_candidates;
  aa_periodicity_candidates c_PSR_interbin_candidates;
  float*                    c_h_PSR_power_candidates    = NULL;
  float*                    c_h_PSR_interbin_candidates = NULL;

  //---------------------------------------------------------------> Progress
  bool memory_allocated                  = false;
  bool memory_cleanup                    = false;
  bool periodicity_did_run               = false;
  bool acceleration_did_run              = false;
  bool jerk_did_run                      = false;
  bool did_notify_of_finishing_component = false;

  // Loop counter variables
  int current_time_chunk = 0;
  int current_range      = 0;

  //---------------------------------------------------------------> Timing
  TimeLog      time_log;
  aa_gpu_timer m_timer;
  aa_gpu_timer m_local_timer;
  aa_gpu_timer m_ddtr_total_timer;
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_PIPELINE_CONTEXT_HPP
