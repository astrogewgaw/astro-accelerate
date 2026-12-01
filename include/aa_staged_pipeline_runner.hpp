#ifndef ASTRO_ACCELERATE_AA_STAGED_PIPELINE_RUNNER_HPP
#define ASTRO_ACCELERATE_AA_STAGED_PIPELINE_RUNNER_HPP

#include <stdio.h>

#include "aa_pipeline_context.hpp"
#include "aa_pipeline_runner.hpp"
#include "aa_pipeline_stages.hpp"

namespace astroaccelerate {

/**
 * \class aa_staged_pipeline_runner
 * \brief Common base of the runners that execute the stages in
 * aa_pipeline_stages.hpp.
 * \details It owns the aa_pipeline_context and implements setup, cleanup and
 * all accessors of aa_pipeline_runner. Derived classes only implement
 * next(status), i.e. the order in which the stages run.
 * \author AstroAccelerate team.
 */
class aa_staged_pipeline_runner : public aa_pipeline_runner
{
public:
  aa_staged_pipeline_runner(
      const aa_pipeline::pipeline&        pipeline_components,
      const aa_pipeline::pipeline_option& pipeline_options,
      const aa_ddtr_strategy&             ddtr_strategy,
      const aa_analysis_strategy&         analysis_strategy,
      const aa_periodicity_strategy&      periodicity_strategy,
      const aa_fdas_strategy&             fdas_strategy,
      const aa_jerk_strategy&             jerk_strategy,
      const bool&                         fdas_enable_custom_fft,
      const bool&                         fdas_enable_inbin,
      const bool&                         fdas_enable_norm,
      const bool&                         fdas_enable_output_ffdot_plan,
      const bool&                         fdas_enable_output_list,
      unsigned short const* const         input_buffer) :
      m_ctx(pipeline_components,
            pipeline_options,
            ddtr_strategy,
            analysis_strategy,
            periodicity_strategy,
            fdas_strategy,
            jerk_strategy,
            fdas_enable_custom_fft,
            fdas_enable_inbin,
            fdas_enable_norm,
            fdas_enable_output_ffdot_plan,
            fdas_enable_output_list,
            input_buffer) {}

  aa_staged_pipeline_runner(const aa_staged_pipeline_runner&) = delete;
  aa_staged_pipeline_runner&
  operator=(const aa_staged_pipeline_runner&) = delete;

  ~aa_staged_pipeline_runner() override {
    // Only call cleanup if memory had been allocated during setup,
    // and if the memory was not already cleaned up using the cleanup method.
    if(m_ctx.memory_allocated && !m_ctx.memory_cleanup) {
      aa_pipeline_stages::cleanup(m_ctx);
    }
    if(m_ctx.ok()) {
      m_ctx.time_log.print(m_ctx.tstart_local);
    }
  }

  void printinfo() {
    printf("----------------------------------------------------------\n");
    printf("Pipeline components:\n");
    for(auto const i : m_ctx.m_pipeline_components) {
      printf("%s\n", component_name(i).c_str());
    }
    printf("\n");
    printf("Component options:\n");
    for(auto const i : m_ctx.m_pipeline_options) {
      printf("%s\n", component_option_description(i).c_str());
    }
    printf("----------------------------------------------------------\n");
  }

  /** \brief Method to setup and allocate memory for the pipeline containers. */
  bool setup() override {
    m_ctx.pipeline_error = PIPELINE_ERROR_NO_ERROR;
    aa_pipeline_stages::set_pipeline_flags(m_ctx);

    if(!m_ctx.memory_allocated) {
      aa_pipeline_stages::allocate(m_ctx);
      if(m_ctx.memory_allocated)
        aa_pipeline_stages::input_data_preprocessing(m_ctx);
    }

    if(m_ctx.memory_allocated) {
      return true;
    }
    else {
      aa_pipeline_stages::cleanup_DDTR(m_ctx);
      return false;
    }
  }

  using aa_pipeline_runner::next;

  /** \brief Override base class next() method to process next time chunk. */
  bool next() override {
    aa_pipeline_runner::status tmp;
    return next(tmp);
  }

  /**
   * \brief Return the pointer to the complete dedispersed output data.
   * \details The array data is only useful once the pipeline has finished
   * running.
   * \details The output buffer is indexed by DM range, DM and time sample.
   */
  float*** output_buffer() override {
    if(m_ctx.memory_allocated) {
      return m_ctx.m_output_buffer;
    }
    return NULL;
  }

  float* h_SPD_snr() override {
    if(m_ctx.memory_allocated && !m_ctx.memory_cleanup) {
      return m_ctx.h_SPD_candidate_list_SNR;
    }
    return NULL;
  }

  unsigned int* h_SPD_ts() override {
    if(m_ctx.memory_allocated && !m_ctx.memory_cleanup) {
      return m_ctx.h_SPD_candidate_list_TS;
    }
    return NULL;
  }

  unsigned int* h_SPD_dm() override {
    if(m_ctx.memory_allocated && !m_ctx.memory_cleanup) {
      return m_ctx.h_SPD_candidate_list_DM;
    }
    return NULL;
  }

  unsigned int* h_SPD_width() override {
    if(m_ctx.memory_allocated && !m_ctx.memory_cleanup) {
      return m_ctx.h_SPD_candidate_list_BW;
    }
    return NULL;
  }

  size_t get_SPD_nCandidates() override { return m_ctx.SPD_nCandidates; }

  // ----------------------- PSR -------------------------
  float* Get_PSR_candidates() override {
    size_t nCandidates = m_ctx.c_PSR_power_candidates.nCandidates();
    m_ctx.c_h_PSR_power_candidates =
        (float*)malloc(nCandidates * 4 * sizeof(float));
    m_ctx.c_PSR_power_candidates.Copy_candidates(
        m_ctx.c_h_PSR_power_candidates);
    return (m_ctx.c_h_PSR_power_candidates);
  }

  float* Get_PSR_interbin_candidates() override {
    size_t nCandidates = m_ctx.c_PSR_interbin_candidates.nCandidates();
    m_ctx.c_h_PSR_interbin_candidates =
        (float*)malloc(nCandidates * 4 * sizeof(float));
    m_ctx.c_PSR_interbin_candidates.Copy_candidates(
        m_ctx.c_h_PSR_interbin_candidates);
    return (m_ctx.c_h_PSR_interbin_candidates);
  }

  void Write_to_disk_PSR_candidates(const char* filename) override {
    m_ctx.c_PSR_power_candidates.Export_candidates_to_file(filename);
  }

  void Write_to_disk_PSR_interbin_candidates(const char* filename) override {
    m_ctx.c_PSR_interbin_candidates.Export_candidates_to_file(filename);
  }

  size_t get_PSR_nCandidates() override {
    return m_ctx.c_PSR_power_candidates.nCandidates();
  }

  size_t get_PSR_interbin_nCandidates() override {
    return m_ctx.c_PSR_interbin_candidates.nCandidates();
  }
  // ----------------------- PSR -------------------------

  int get_current_range() override {
    return (m_ctx.current_range > 0 ? m_ctx.current_range - 1
                                    : m_ctx.nRanges - 1);
  }

  int get_current_tchunk() override {
    return (m_ctx.current_range > 0 ? m_ctx.current_time_chunk
                                    : m_ctx.current_time_chunk - 1);
  }

  long int get_current_inc() override {
    int temp_range =
        (m_ctx.current_range > 0 ? m_ctx.current_range - 1 : m_ctx.nRanges - 1);
    if(temp_range == m_ctx.nRanges - 1 && m_ctx.current_time_chunk > 0) {
      return (m_ctx.inc - m_ctx.t_processed[0][m_ctx.current_time_chunk - 1]);
    }
    else {
      return (m_ctx.inc);
    }
  }

  /** \brief De-allocate memory for this pipeline instance. */
  bool cleanup() override { return aa_pipeline_stages::cleanup(m_ctx); }

protected:
  aa_pipeline_context m_ctx;
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_STAGED_PIPELINE_RUNNER_HPP
