#include <iostream>

#include "aa_periodicity_plan.hpp"
#include "aa_periodicity_strategy.hpp"

using namespace astroaccelerate;

namespace {

/** \brief Periodicity plan with one DM range of 100 trials. */
aa_periodicity_plan make_plan(const float sigma_cutoff,
                              const float sigma_outlier_rejection_threshold,
                              const int   nHarmonics) {
  float     dm_low[]  = {0.0f};
  float     dm_high[] = {100.0f};
  float     dm_step[] = {1.0f};
  int       inBin[]   = {1};
  const int ndms[]    = {100};
  return aa_periodicity_plan(sigma_cutoff,
                             true,
                             sigma_outlier_rejection_threshold,
                             nHarmonics,
                             1,     // harmonic sum algorithm
                             false, // scalloping loss mitigation
                             true,  // interbinning
                             0,     // candidate selection algorithm
                             1 << 20,
                             64e-6,
                             1,
                             dm_low,
                             dm_high,
                             dm_step,
                             inBin,
                             ndms);
}

} // namespace

int main() {
  std::cout << "Running test_periodicity_strategy_1.cpp" << std::endl;
  const size_t available_memory = size_t(4) << 30;

  // Zero harmonics and a zero outlier rejection threshold must not give a
  // ready strategy.
  aa_periodicity_plan     invalid_plan = make_plan(0.0f, 0.0f, 0);
  aa_periodicity_strategy invalid_strategy(invalid_plan, available_memory);
  if(invalid_strategy.ready()) {
    std::cout << "Fail: strategy with invalid parameters is ready."
              << std::endl;
    return 0;
  }

  // Valid parameters with ample memory give a ready strategy.
  aa_periodicity_plan     valid_plan = make_plan(6.0f, 3.0f, 32);
  aa_periodicity_strategy valid_strategy(valid_plan, available_memory);
  if(!valid_strategy.ready()) {
    std::cout << "Fail: strategy with valid parameters is not ready."
              << std::endl;
    return 0;
  }

  std::cout << "Runs" << std::endl;
  return 0;
}
