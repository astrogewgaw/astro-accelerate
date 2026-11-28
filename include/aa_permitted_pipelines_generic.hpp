#ifndef ASTRO_ACCELERATE_AA_PERMITTED_PIPELINES_GENERIC_HPP
#define ASTRO_ACCELERATE_AA_PERMITTED_PIPELINES_GENERIC_HPP

#include "aa_staged_pipeline_runner.hpp"

namespace astroaccelerate {

/**
 * \class aa_permitted_pipelines_generic
 * \brief Sequential runner for dedispersion, single pulse search,
 * periodicity, FDAS and jerk search.
 * \details Calls the stages in aa_pipeline_stages.hpp one after another on
 * the calling thread. Each call of next() processes one (time chunk, DM
 * range) pair. After all chunks have been processed, each further call of
 * next() finishes one component: DDTR/SPD, then periodicity, FDAS and jerk
 * search (if requested).
 * \details This is the reference implementation of the step semantics;
 * aa_taskflow_pipeline runs the same stages through a Taskflow task graph.
 * \author AstroAccelerate team.
 */
class aa_permitted_pipelines_generic : public aa_staged_pipeline_runner
{
public:
  using aa_staged_pipeline_runner::aa_staged_pipeline_runner;
  using aa_staged_pipeline_runner::next;

  /** \brief Process the next step of the pipeline. Also provides a status code.
   */
  bool next(aa_pipeline_runner::status& status_code) override {
    if(!m_ctx.memory_allocated) {
      return false;
    }
    return run_pipeline(status_code);
  }

private:
  /**
   * \brief Run one step of the pipeline.
   * \details Returning true indicates there is more to process.
   * \details Returning false indicates the pipeline is finished running or
   * encountered an error.
   * \returns Whether further steps are available (true) or not (false).
   */
  bool run_pipeline(aa_pipeline_runner::status& status_code) {
    namespace stages         = aa_pipeline_stages;
    aa_pipeline_context& ctx = m_ctx;

    stages::step_prologue(ctx);

    if(ctx.ddtr_done()) {
      if(!ctx.did_notify_of_finishing_component) {
        stages::ddtr_finish(ctx);
        status_code = aa_pipeline_runner::status::finished_component;
        return true;
      }
      if(!ctx.periodicity_did_run && ctx.do_periodicity_search) {
        bool return_value = stages::periodicity(ctx);
        status_code       = aa_pipeline_runner::status::finished_component;
        return return_value;
      }
      if(!ctx.acceleration_did_run && ctx.do_fdas) {
        bool return_value = stages::acceleration(ctx);
        status_code       = aa_pipeline_runner::status::finished_component;
        return return_value;
      }
      if(!ctx.jerk_did_run && ctx.do_jerk) {
        bool return_value = stages::jerk_search(ctx);
        status_code       = aa_pipeline_runner::status::finished_component;
        return return_value;
      }
      // There are no more chunks to process, and all components have run.
      status_code = aa_pipeline_runner::status::finished;
      return false;
    }

    stages::ddtr_step_begin(ctx);

    //------------------> Chunk preamble
    if(ctx.current_range == 0 && ctx.ok()) {
      stages::chunk_begin(ctx);
      stages::load_chunk(ctx);
      stages::zero_dm(ctx);
      stages::input_normalization(ctx);
      stages::corner_turn(ctx);
      stages::old_rfi(ctx);
      stages::chunk_end(ctx);
    }

    //------------------> Dedispersion and single pulse search of one DM range
    if(ctx.ok()) {
      stages::range_begin(ctx);
      stages::set_dedispersion_constants(ctx);
      stages::binning(ctx);
      stages::dedispersion(ctx);
      stages::output_normalization(ctx);
      stages::copy_to_host(ctx);
      stages::single_pulse_search(ctx);
      stages::range_end(ctx);
    }

    stages::advance(ctx);

    // Anomalous pipeline termination
    if(!ctx.ok()) {
      stages::cleanup_DDTR(ctx);
      status_code = aa_pipeline_runner::status::error;
      return false;
    }
    status_code = aa_pipeline_runner::status::has_more;
    return true;
  }
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_PERMITTED_PIPELINES_GENERIC_HPP
