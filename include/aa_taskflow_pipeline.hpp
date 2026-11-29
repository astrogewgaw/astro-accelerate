#ifndef ASTRO_ACCELERATE_AA_TASKFLOW_PIPELINE_HPP
#define ASTRO_ACCELERATE_AA_TASKFLOW_PIPELINE_HPP

#include <memory>
#include <ostream>

#include "aa_staged_pipeline_runner.hpp"

namespace astroaccelerate {

/**
 * \class aa_taskflow_pipeline
 * \brief Runner that executes the pipeline stages through a Taskflow task
 * graph (see aa_pipeline_scheduler.hpp).
 * \details It runs the same stages (aa_pipeline_stages.hpp) in the same order
 * and with the same step semantics as aa_permitted_pipelines_generic: next()
 * runs one step of the graph, run_all() runs all remaining steps as a single
 * graph execution.
 * \details The stages run on a Taskflow worker thread that is bound to the
 * CUDA device that was current on the thread that first ran the pipeline.
 * \details Taskflow is only used in the implementation file, so this header
 * does not require Taskflow or C++20.
 * \author AstroAccelerate team.
 */
class aa_taskflow_pipeline : public aa_staged_pipeline_runner
{
public:
  aa_taskflow_pipeline(const aa_pipeline::pipeline&        pipeline_components,
                       const aa_pipeline::pipeline_option& pipeline_options,
                       const aa_ddtr_strategy&             ddtr_strategy,
                       const aa_analysis_strategy&         analysis_strategy,
                       const aa_periodicity_strategy&      periodicity_strategy,
                       const aa_fdas_strategy&             fdas_strategy,
                       const aa_jerk_strategy&             jerk_strategy,
                       const bool& fdas_enable_custom_fft,
                       const bool& fdas_enable_inbin,
                       const bool& fdas_enable_norm,
                       const bool& fdas_enable_output_ffdot_plan,
                       const bool& fdas_enable_output_list,
                       unsigned short const* const input_buffer);

  ~aa_taskflow_pipeline() override;

  using aa_staged_pipeline_runner::next;

  /** \brief Process the next step of the pipeline. Also provides a status code.
   */
  bool next(aa_pipeline_runner::status& status_code) override;

  /** \brief Run all remaining steps of the pipeline as one graph execution. */
  bool run_all(aa_pipeline_runner::status& status_code) override;

  /**
   * \brief Write the task graph in GraphViz format.
   * \details The graph depends only on the requested components, so it can
   * be written before the pipeline runs.
   * \returns true (the graph is always available).
   */
  bool dump_graph(std::ostream& os);

private:
  class impl;
  std::unique_ptr<impl> m_impl;

  /** \brief Create the scheduler on first use, once the pipeline flags are set.
   */
  impl& scheduler();
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_TASKFLOW_PIPELINE_HPP
