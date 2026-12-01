#ifndef ASTRO_ACCELERATE_AA_PIPELINE_SCHEDULER_HPP
#define ASTRO_ACCELERATE_AA_PIPELINE_SCHEDULER_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include <taskflow/taskflow.hpp>

namespace astroaccelerate {

/**
 * \brief Result of one pipeline step.
 * \details The values match aa_pipeline_runner::status, which is not used
 * directly so that this header does not depend on CUDA headers.
 */
enum class aa_pipeline_step_status : int {
  error              = -1,
  finished           = 0,
  has_more           = 1,
  finished_component = 2
};

/**
 * \class aa_pipeline_scheduler
 * \brief Executes the pipeline stages as a Taskflow task graph.
 *
 * \details The scheduler knows the structure of the pipeline (which stages
 * exist, in which order and under which conditions they run) but not what the
 * stages do: they are supplied as callables in a description. This keeps the
 * scheduler free of CUDA and lets it be tested with mock stages.
 *
 * The graph has the following structure (condition tasks in []):
 *
 * \verbatim
   start -> prologue -> [dispatch]
   [dispatch]  0   -> range_step  -> [after_range_step]
               1   -> ddtr_finish -> [after_ddtr_finish]
               2+k -> component k -> [after_component_k]
               end -> finished
   [after_*]   0   -> prologue (next step)
               1   -> stop

   range_step:
   ddtr_step_begin -> [chunk_preamble?]
   [chunk_preamble?]  0 -> chunk_preamble -> [chunk_preamble_done]
                      1 -> [range_body?]
   [chunk_preamble_done] -> [range_body?]
   [range_body?]      0 -> range_body -> [range_body_done] -> advance
                      1 -> advance
   \endverbatim
 *
 * step() runs the graph for exactly one step: the after_* condition task stops
 * the graph after the selected segment. run_all() lets the after_* tasks loop
 * back to the prologue until the pipeline is finished or failed. Both modes
 * therefore execute the same tasks in the same order.
 *
 * All tasks of one graph run one after another, so a single worker thread is
 * sufficient. The worker interface can be used to bind workers to a CUDA
 * device.
 */
class aa_pipeline_scheduler
{
public:
  /** \brief A named stage without a result. */
  struct stage {
    std::string           name;
    std::function<void()> work;
  };

  /** \brief A named post-dedispersion component; work returns the step result.
   */
  struct component_stage {
    std::string           name;
    std::function<bool()> work;
  };

  /** \brief The stages and conditions of a pipeline. */
  struct description {
    std::function<void()> step_prologue; /**< Run at the start of every step. */
    std::function<bool()>
        ddtr_done; /**< True when all chunks and ranges are processed. */
    std::function<bool()> run_chunk_preamble; /**< True if the chunk preamble
                                                 runs in this step. */
    std::function<bool()> ok; /**< True if no stage reported an error. */
    std::function<void()>
                       ddtr_step_begin; /**< First task of every DDTR step. */
    std::vector<stage> chunk_preamble;  /**< Stages run once per time chunk. */
    std::vector<stage> range_body;  /**< Stages run once per (chunk, range). */
    std::function<void()> advance;  /**< Move to the next range / chunk. */
    std::function<void()> on_error; /**< Cleanup after a failed DDTR step. */
    std::function<void()> ddtr_finish; /**< Finish the DDTR component. */
    std::vector<component_stage>
        components; /**< Enabled components run after DDTR, in order. */
  };

  explicit aa_pipeline_scheduler(
      description                          desc,
      std::shared_ptr<tf::WorkerInterface> worker_interface = nullptr,
      const std::size_t                    num_workers      = 1) :
      m_desc(std::move(desc)),
      m_executor(num_workers, std::move(worker_interface)),
      m_graph("aa_pipeline") {
    build();
  }

  aa_pipeline_scheduler(const aa_pipeline_scheduler&)            = delete;
  aa_pipeline_scheduler& operator=(const aa_pipeline_scheduler&) = delete;

  /**
   * \brief Run one step of the pipeline.
   * \returns true if further steps are available, false when the pipeline is
   * finished or failed. Exceptions thrown by a stage are rethrown.
   */
  bool step(aa_pipeline_step_status& status) {
    m_loop = false;
    m_executor.run(m_graph).get();
    status = m_status;
    return m_result;
  }

  /**
   * \brief Run all remaining steps of the pipeline.
   * \returns The result of the last step: false, with status finished or
   * error, unless a component stage asked to continue.
   */
  bool run_all(aa_pipeline_step_status& status) {
    m_loop = true;
    m_executor.run(m_graph).get();
    m_loop = false;
    status = m_status;
    return m_result;
  }

  /** \brief Write the task graph in GraphViz format. */
  void dump(std::ostream& os) const { m_graph.dump(os); }

private:
  enum : int { next_step = 0, stop_graph = 1 };

  /** \brief Chain the stages of a segment into a linear sub-graph. */
  static void chain(tf::Taskflow& flow, const std::vector<stage>& stages) {
    tf::Task previous;
    for(const stage& s : stages) {
      tf::Task t = flow.emplace(s.work).name(s.name);
      if(!previous.empty())
        previous.precede(t);
      previous = t;
    }
  }

  /** \brief Condition result of an after_* task. */
  int continue_or_stop() const {
    return (m_loop && m_result) ? next_step : stop_graph;
  }

  void build() {
    //--------------------------------------------------------> range_step
    chain(m_chunk_preamble, m_desc.chunk_preamble);
    chain(m_range_body, m_desc.range_body);

    tf::Task step_begin =
        m_range_step.emplace(m_desc.ddtr_step_begin).name("ddtr_step_begin");
    tf::Task preamble_cond =
        m_range_step
            .emplace([this]() { return m_desc.run_chunk_preamble() ? 0 : 1; })
            .name("chunk_preamble?");
    tf::Task preamble =
        m_range_step.composed_of(m_chunk_preamble).name("chunk_preamble");
    tf::Task preamble_done =
        m_range_step.emplace([]() { return 0; }).name("chunk_preamble_done");
    tf::Task range_cond =
        m_range_step.emplace([this]() { return m_desc.ok() ? 0 : 1; })
            .name("range_body?");
    tf::Task body = m_range_step.composed_of(m_range_body).name("range_body");
    tf::Task body_done =
        m_range_step.emplace([]() { return 0; }).name("range_body_done");
    tf::Task advance = m_range_step.emplace(m_desc.advance).name("advance");

    step_begin.precede(preamble_cond);
    preamble_cond.precede(preamble, range_cond);
    preamble.precede(preamble_done);
    preamble_done.precede(range_cond);
    range_cond.precede(body, advance);
    body.precede(body_done);
    body_done.precede(advance);

    //--------------------------------------------------------> top level
    tf::Task start    = m_graph.emplace([]() {}).name("start");
    tf::Task prologue = m_graph.emplace(m_desc.step_prologue).name("prologue");
    tf::Task stop     = m_graph.emplace([]() {}).name("stop");
    tf::Task dispatch =
        m_graph.emplace([this]() { return select_segment(); }).name("dispatch");
    start.precede(prologue);
    prologue.precede(dispatch);

    // 0: one DDTR step
    tf::Task range_step  = m_graph.composed_of(m_range_step).name("range_step");
    tf::Task after_range = m_graph
                               .emplace([this]() {
                                 if(!m_desc.ok()) {
                                   m_desc.on_error();
                                   m_status = aa_pipeline_step_status::error;
                                   m_result = false;
                                 }
                                 else {
                                   m_status = aa_pipeline_step_status::has_more;
                                   m_result = true;
                                 }
                                 return continue_or_stop();
                               })
                               .name("after_range_step");
    range_step.precede(after_range);
    after_range.precede(prologue, stop);

    // 1: finish DDTR
    tf::Task ddtr_finish =
        m_graph.emplace(m_desc.ddtr_finish).name("ddtr_finish");
    tf::Task after_ddtr_finish =
        m_graph
            .emplace([this]() {
              m_ddtr_finished = true;
              m_status        = aa_pipeline_step_status::finished_component;
              m_result        = true;
              return continue_or_stop();
            })
            .name("after_ddtr_finish");
    ddtr_finish.precede(after_ddtr_finish);
    after_ddtr_finish.precede(prologue, stop);

    // 2+k: components after DDTR
    std::vector<tf::Task> component_tasks;
    for(std::size_t k = 0; k < m_desc.components.size(); k++) {
      tf::Task component = m_graph
                               .emplace([this, k]() {
                                 m_component_result =
                                     m_desc.components[k].work();
                               })
                               .name(m_desc.components[k].name);
      tf::Task after_component =
          m_graph
              .emplace([this]() {
                ++m_next_component;
                m_status = aa_pipeline_step_status::finished_component;
                m_result = m_component_result;
                return continue_or_stop();
              })
              .name("after_" + m_desc.components[k].name);
      component.precede(after_component);
      after_component.precede(prologue, stop);
      component_tasks.push_back(component);
    }

    // last: everything has run
    tf::Task finished = m_graph
                            .emplace([this]() {
                              m_status = aa_pipeline_step_status::finished;
                              m_result = false;
                            })
                            .name("finished");

    // The order of the successors defines the indices returned by dispatch.
    dispatch.precede(range_step, ddtr_finish);
    for(tf::Task& t : component_tasks)
      dispatch.precede(t);
    dispatch.precede(finished);
  }

  /** \brief Index of the dispatch successor that runs the next step. */
  int select_segment() const {
    if(!m_desc.ddtr_done())
      return 0;
    if(!m_ddtr_finished)
      return 1;
    if(m_next_component < m_desc.components.size()) {
      return 2 + static_cast<int>(m_next_component);
    }
    return 2 + static_cast<int>(m_desc.components.size());
  }

  description  m_desc;
  tf::Executor m_executor;
  tf::Taskflow m_graph;
  tf::Taskflow m_range_step{"range_step"};
  tf::Taskflow m_chunk_preamble{"chunk_preamble"};
  tf::Taskflow m_range_body{"range_body"};

  // Progress; only accessed by the (sequential) tasks of the graph and by
  // step()/run_all() before and after the graph runs.
  bool                    m_loop             = false;
  bool                    m_ddtr_finished    = false;
  std::size_t             m_next_component   = 0;
  bool                    m_component_result = false;
  bool                    m_result           = false;
  aa_pipeline_step_status m_status = aa_pipeline_step_status::finished;
};

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_PIPELINE_SCHEDULER_HPP
