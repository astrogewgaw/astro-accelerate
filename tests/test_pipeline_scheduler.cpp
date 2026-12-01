/**
 * CPU-only test of aa_pipeline_scheduler.
 *
 * The scheduler is driven with mock stages that record their invocation in a
 * trace. The trace and the status sequence are compared against a reference
 * implementation of the step logic of the former sequential runner
 * (aa_permitted_pipelines_generic, removed), for
 * several pipeline shapes, with and without injected errors, in step mode and
 * in run_all mode.
 */
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "aa_pipeline_scheduler.hpp"

using namespace astroaccelerate;

namespace {

/** Mock pipeline state; mirrors the parts of aa_pipeline_context that drive the
 * step logic. */
struct mock_pipeline {
  int  num_tchunks = 0;
  int  nRanges     = 0;
  int  chunk       = 0;
  int  range       = 0;
  bool error       = false;

  std::vector<std::string> components;      // enabled components, in order
  std::string              fail_at;         // stage name that fails ...
  int                      fail_count = -1; // ... on this invocation (0-based)
  int                      calls_of_fail_stage = 0;
  std::string              throw_at; // stage name that throws

  bool        ddtr_finished  = false;
  std::size_t next_component = 0;

  std::vector<std::string> trace;

  void record(const std::string& name) {
    trace.push_back(name + "(" + std::to_string(chunk) + "," +
                    std::to_string(range) + ")");
    if(name == throw_at)
      throw std::runtime_error("stage " + name + " threw");
    if(name == fail_at) {
      if(calls_of_fail_stage == fail_count)
        error = true;
      ++calls_of_fail_stage;
    }
  }

  void advance() {
    record("advance");
    ++range;
    if(range >= nRanges) {
      ++chunk;
      range = 0;
    }
  }
};

const std::vector<std::string> preamble_names = {"chunk_begin",
                                                 "load_chunk",
                                                 "zero_dm",
                                                 "input_normalization",
                                                 "corner_turn",
                                                 "old_rfi",
                                                 "chunk_end"};
const std::vector<std::string> body_names     = {"range_begin",
                                                 "set_dedispersion_constants",
                                                 "binning",
                                                 "dedispersion",
                                                 "output_normalization",
                                                 "copy_to_host",
                                                 "single_pulse_search",
                                                 "range_end"};

/** Reference: the step logic of the former sequential runner
 * (aa_permitted_pipelines_generic::run_pipeline), which defined the
 * contract of next(status).
 */
bool reference_step(mock_pipeline& p, aa_pipeline_step_status& status) {
  p.record("prologue");
  if(p.chunk >= p.num_tchunks) {
    if(!p.ddtr_finished) {
      p.record("ddtr_finish");
      p.ddtr_finished = true;
      status          = aa_pipeline_step_status::finished_component;
      return true;
    }
    if(p.next_component < p.components.size()) {
      p.record(p.components[p.next_component++]);
      status = aa_pipeline_step_status::finished_component;
      return true;
    }
    status = aa_pipeline_step_status::finished;
    return false;
  }
  p.record("ddtr_step_begin");
  if(p.range == 0 && !p.error) {
    for(const auto& n : preamble_names)
      p.record(n);
  }
  if(!p.error) {
    for(const auto& n : body_names)
      p.record(n);
  }
  p.advance();
  if(p.error) {
    p.record("on_error");
    status = aa_pipeline_step_status::error;
    return false;
  }
  status = aa_pipeline_step_status::has_more;
  return true;
}

aa_pipeline_scheduler::description describe(mock_pipeline& p) {
  aa_pipeline_scheduler::description d;
  d.step_prologue      = [&p]() { p.record("prologue"); };
  d.ddtr_done          = [&p]() { return p.chunk >= p.num_tchunks; };
  d.run_chunk_preamble = [&p]() { return p.range == 0 && !p.error; };
  d.ok                 = [&p]() { return !p.error; };
  d.ddtr_step_begin    = [&p]() { p.record("ddtr_step_begin"); };
  for(const auto& n : preamble_names) {
    d.chunk_preamble.push_back({n, [&p, n]() { p.record(n); }});
  }
  for(const auto& n : body_names) {
    d.range_body.push_back({n, [&p, n]() { p.record(n); }});
  }
  d.advance     = [&p]() { p.advance(); };
  d.on_error    = [&p]() { p.record("on_error"); };
  d.ddtr_finish = [&p]() { p.record("ddtr_finish"); };
  for(const auto& c : p.components) {
    d.components.push_back({c, [&p, c]() {
                              p.record(c);
                              return true;
                            }});
  }
  return d;
}

struct run_result {
  std::vector<std::string> trace;
  std::vector<int>         statuses;
  bool                     last_return = false;
};

const int max_steps = 1000;

run_result run_reference(mock_pipeline p) {
  run_result              r;
  aa_pipeline_step_status s;
  bool                    more = true;
  for(int i = 0; more && i < max_steps; i++) {
    more = reference_step(p, s);
    r.statuses.push_back(static_cast<int>(s));
  }
  r.trace       = p.trace;
  r.last_return = more;
  return r;
}

run_result run_steps(mock_pipeline p) {
  run_result              r;
  aa_pipeline_scheduler   scheduler(describe(p));
  aa_pipeline_step_status s;
  bool                    more = true;
  for(int i = 0; more && i < max_steps; i++) {
    more = scheduler.step(s);
    r.statuses.push_back(static_cast<int>(s));
  }
  r.trace       = p.trace;
  r.last_return = more;
  return r;
}

run_result run_all(mock_pipeline p) {
  run_result              r;
  aa_pipeline_scheduler   scheduler(describe(p));
  aa_pipeline_step_status s;
  r.last_return = scheduler.run_all(s);
  r.statuses.push_back(static_cast<int>(s));
  r.trace = p.trace;
  return r;
}

int failures = 0;

void check(bool condition, const std::string& what) {
  if(!condition) {
    std::cout << "FAILED: " << what << std::endl;
    ++failures;
  }
}

std::string describe_case(const mock_pipeline& p) {
  std::ostringstream os;
  os << "chunks=" << p.num_tchunks << " ranges=" << p.nRanges
     << " components=" << p.components.size();
  if(!p.fail_at.empty())
    os << " fail_at=" << p.fail_at << "#" << p.fail_count;
  return os.str();
}

void test_case(const mock_pipeline& p) {
  const std::string name = describe_case(p);
  run_result        ref  = run_reference(p);
  run_result        st   = run_steps(p);
  run_result        all  = run_all(p);

  check(ref.trace == st.trace, name + ": step() trace differs from reference");
  check(ref.statuses == st.statuses,
        name + ": step() status sequence differs from reference");
  check(ref.last_return == st.last_return,
        name + ": step() final return value differs from reference");
  check(ref.trace == all.trace,
        name + ": run_all() trace differs from reference");
  check(ref.statuses.back() == all.statuses.back(),
        name + ": run_all() final status differs from reference");
  check(ref.last_return == all.last_return,
        name + ": run_all() return value differs from reference");

  // Expected status sequence without errors:
  // has_more x (chunks*ranges), finished_component x (1 + components), finished
  if(p.fail_at.empty()) {
    std::vector<int> expected;
    for(int i = 0; i < p.num_tchunks * p.nRanges; i++) {
      expected.push_back(static_cast<int>(aa_pipeline_step_status::has_more));
    }
    for(std::size_t i = 0; i < 1 + p.components.size(); i++) {
      expected.push_back(
          static_cast<int>(aa_pipeline_step_status::finished_component));
    }
    expected.push_back(static_cast<int>(aa_pipeline_step_status::finished));
    check(st.statuses == expected,
          name + ": status sequence differs from the documented contract");
  }
}

void test_exception() {
  mock_pipeline p;
  p.num_tchunks = 2;
  p.nRanges     = 2;
  p.throw_at    = "dedispersion";
  bool caught   = false;
  try {
    run_steps(p);
  }
  catch(const std::runtime_error&) {
    caught = true;
  }
  check(caught, "exception thrown by a stage is propagated by step()");

  caught = false;
  try {
    run_all(p);
  }
  catch(const std::runtime_error&) {
    caught = true;
  }
  check(caught, "exception thrown by a stage is propagated by run_all()");
}

} // namespace

int main() {
  std::cout << "Running test_pipeline_scheduler" << std::endl;

  const std::vector<std::vector<std::string>> component_sets = {
      {},
      {"periodicity"},
      {"periodicity", "acceleration", "jerk_search"},
      {"acceleration"}};

  int cases = 0;
  for(int chunks : {0, 1, 3}) {
    for(int ranges : {1, 2, 4}) {
      for(const auto& components : component_sets) {
        mock_pipeline p;
        p.num_tchunks = chunks;
        p.nRanges     = ranges;
        p.components  = components;
        test_case(p);
        ++cases;

        // Inject an error into each stage of the DDTR step, at different
        // invocations.
        std::vector<std::string> failing = preamble_names;
        failing.insert(failing.end(), body_names.begin(), body_names.end());
        failing.push_back("prologue");
        failing.push_back("advance");
        for(const auto& stage : failing) {
          for(int count : {0, 1, 2}) {
            mock_pipeline q = p;
            q.fail_at       = stage;
            q.fail_count    = count;
            test_case(q);
            ++cases;
          }
        }
      }
    }
  }

  test_exception();

  // The graph can be dumped for inspection.
  {
    mock_pipeline p;
    p.num_tchunks = 1;
    p.nRanges     = 1;
    p.components  = {"periodicity"};
    aa_pipeline_scheduler scheduler(describe(p));
    std::ostringstream    os;
    scheduler.dump(os);
    check(os.str().find("range_body") != std::string::npos,
          "graph dump contains the range body");
  }

  std::cout << "Ran " << cases << " cases." << std::endl;
  if(failures == 0) {
    std::cout << "Test passed" << std::endl;
    return 0;
  }
  std::cout << "Test failed with " << failures << " failures" << std::endl;
  return 1;
}
