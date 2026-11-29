#include "aa_taskflow_pipeline.hpp"

#include <cuda_runtime.h>

#include <exception>
#include <string>

#include "aa_log.hpp"
#include "aa_pipeline_scheduler.hpp"
#include "aa_pipeline_stages.hpp"

namespace astroaccelerate {

namespace {

/**
 * \brief Binds every Taskflow worker thread to a CUDA device.
 * \details The current CUDA device is a per-thread setting, so worker threads
 * have to select the device that the pipeline memory was allocated on.
 */
class cuda_device_worker : public tf::WorkerInterface
{
public:
  explicit cuda_device_worker(const int device) : m_device(device) {}

  void scheduler_prologue(tf::Worker&) override {
    cudaError_t e = cudaSetDevice(m_device);
    if(e != cudaSuccess) {
      LOG(log_level::error,
          "Taskflow worker could not select CUDA device " +
              std::to_string(m_device) + " (" +
              std::string(cudaGetErrorString(e)) + ")");
    }
  }

  void scheduler_epilogue(tf::Worker&, std::exception_ptr) override {}

private:
  int m_device;
};

/**
 * \brief Pick up a CUDA error left on the calling thread.
 * \details The CUDA "last error" is per thread. The sequential runner ran
 * setup() and all steps on the calling thread, so the step prologue also
 * reported errors left there (e.g. by setup()). The stages now run on a
 * worker thread, so the calling thread is checked here in the same way.
 */
void check_caller_cuda_error(aa_pipeline_context& ctx) {
  cudaError_t e = cudaGetLastError();
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_GENERAL_GPU_ERROR;
    LOG(log_level::error,
        "GPU error at the pipeline start. (" +
            std::string(cudaGetErrorString(e)) + ")");
  }
}

aa_pipeline_runner::status to_runner_status(const aa_pipeline_step_status s) {
  return static_cast<aa_pipeline_runner::status>(static_cast<int>(s));
}

/** \brief Describe the pipeline stages operating on ctx for the scheduler. */
aa_pipeline_scheduler::description describe(aa_pipeline_context& ctx) {
  namespace stages = aa_pipeline_stages;
  using stage      = aa_pipeline_scheduler::stage;
  auto bind        = [&ctx](void (*f)(aa_pipeline_context&)) {
    return [&ctx, f]() { f(ctx); };
  };

  aa_pipeline_scheduler::description d;
  d.step_prologue      = bind(stages::step_prologue);
  d.ddtr_done          = [&ctx]() { return ctx.ddtr_done(); };
  d.run_chunk_preamble = [&ctx]() {
    return ctx.current_range == 0 && ctx.ok();
  };
  d.ok              = [&ctx]() { return ctx.ok(); };
  d.ddtr_step_begin = bind(stages::ddtr_step_begin);

  d.chunk_preamble = {
      stage{"chunk_begin", bind(stages::chunk_begin)},
      stage{"load_chunk", bind(stages::load_chunk)},
      stage{"zero_dm", bind(stages::zero_dm)},
      stage{"input_normalization", bind(stages::input_normalization)},
      stage{"corner_turn", bind(stages::corner_turn)},
      stage{"old_rfi", bind(stages::old_rfi)},
      stage{"chunk_end", bind(stages::chunk_end)},
  };

  // The range body is a linear chain, so execution is identical to the
  // sequential runner. copy_to_host and single_pulse_search only read
  // d_DDTR_output and are the first candidates to run concurrently.
  d.range_body = {
      stage{"range_begin", bind(stages::range_begin)},
      stage{"set_dedispersion_constants",
            bind(stages::set_dedispersion_constants)},
      stage{"binning", bind(stages::binning)},
      stage{"dedispersion", bind(stages::dedispersion)},
      stage{"output_normalization", bind(stages::output_normalization)},
      stage{"copy_to_host", bind(stages::copy_to_host)},
      stage{"single_pulse_search", bind(stages::single_pulse_search)},
      stage{"range_end", bind(stages::range_end)},
  };

  d.advance     = bind(stages::advance);
  d.on_error    = [&ctx]() { stages::cleanup_DDTR(ctx); };
  d.ddtr_finish = bind(stages::ddtr_finish);

  if(ctx.do_periodicity_search) {
    d.components.push_back(
        {"periodicity", [&ctx]() { return stages::periodicity(ctx); }});
  }
  if(ctx.do_fdas) {
    d.components.push_back(
        {"acceleration_fdas", [&ctx]() { return stages::acceleration(ctx); }});
  }
  if(ctx.do_jerk) {
    d.components.push_back(
        {"jerk_search", [&ctx]() { return stages::jerk_search(ctx); }});
  }
  return d;
}

} // namespace

class aa_taskflow_pipeline::impl
{
public:
  impl(aa_pipeline_context& ctx, const int device) :
      m_scheduler(describe(ctx),
                  tf::make_worker_interface<cuda_device_worker>(device),
                  1) {}

  aa_pipeline_scheduler m_scheduler;
};

aa_taskflow_pipeline::aa_taskflow_pipeline(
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
    aa_staged_pipeline_runner(pipeline_components,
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

// The scheduler (and its worker thread) is destroyed before the context
// that its tasks refer to, because m_impl is a member of this class and the
// context belongs to the base class.
aa_taskflow_pipeline::~aa_taskflow_pipeline() = default;

aa_taskflow_pipeline::impl& aa_taskflow_pipeline::scheduler() {
  if(!m_impl) {
    int device = 0;
    cudaGetDevice(&device);
    m_impl = std::make_unique<impl>(m_ctx, device);
  }
  return *m_impl;
}

bool aa_taskflow_pipeline::next(aa_pipeline_runner::status& status_code) {
  if(!m_ctx.memory_allocated) {
    return false;
  }
  check_caller_cuda_error(m_ctx);
  aa_pipeline_step_status s;
  bool                    return_value = scheduler().m_scheduler.step(s);
  status_code                          = to_runner_status(s);
  return return_value;
}

bool aa_taskflow_pipeline::run_all(aa_pipeline_runner::status& status_code) {
  if(!m_ctx.memory_allocated) {
    return false;
  }
  check_caller_cuda_error(m_ctx);
  aa_pipeline_step_status s;
  bool                    return_value = scheduler().m_scheduler.run_all(s);
  status_code                          = to_runner_status(s);
  return return_value;
}

bool aa_taskflow_pipeline::dump_graph(std::ostream& os) {
  // The graph is built from the requested components; make sure the flags
  // are set even if setup() has not run yet.
  if(!m_impl)
    aa_pipeline_stages::set_pipeline_flags(m_ctx);
  scheduler().m_scheduler.dump(os);
  return true;
}

} // namespace astroaccelerate
