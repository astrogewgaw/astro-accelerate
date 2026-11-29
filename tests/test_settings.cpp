/**
 * CPU-only test of the TOML settings reader (aa_settings.hpp).
 */
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "aa_settings.hpp"

#ifndef AA_SOURCE_DIR // defined by CMake
#define AA_SOURCE_DIR "."
#endif

using namespace astroaccelerate;
using component        = aa_pipeline::component;
using component_option = aa_pipeline::component_option;

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
  if(!condition) {
    std::cout << "FAILED: " << what << std::endl;
    ++failures;
  }
}

aa_settings defaults() {
  aa_settings s;
  s.flags.set_standalone_defaults();
  return s;
}

const std::string minimal = R"(
[dedispersion]
ranges = [ { low = 0, high = 100, step = 0.5 } ]
)";

/** Parse text expecting an error that contains the given fragment. */
void expect_error(const std::string& text,
                  const std::string& fragment,
                  const std::string& what) {
  aa_settings s        = defaults();
  s.flags.sigma_cutoff = 42.0f;
  std::string error;
  const bool  ok = aa_parse_settings(text, "test.toml", s, error);
  check(!ok, what + ": parsing fails");
  check(error.find(fragment) != std::string::npos,
        what + ": error mentions \"" + fragment + "\" (got: " + error + ")");
  check(s.flags.sigma_cutoff == 42.0f, what + ": settings unchanged on error");
}

} // namespace

int main() {
  std::cout << "Running test_settings" << std::endl;

  // Minimal file: defaults are kept, dedispersion is always requested.
  {
    aa_settings s = defaults();
    std::string error;
    check(aa_parse_settings(minimal, "minimal.toml", s, error),
          "minimal settings parse: " + error);
    check(s.pipeline == aa_pipeline::pipeline{component::dedispersion},
          "only dedispersion is requested by default");
    check(s.options.empty(), "no component options by default");
    check(s.ddtr_plan.range() == 1 && s.ddtr_plan.user_dm(0).high == 100.0f &&
              s.ddtr_plan.user_dm(0).inBin == 1,
          "the DM range is read, in_bin defaults to 1");
    check(s.flags.periodicity_nHarmonics == 32 && s.ddtr_plan.power() == 2.0f,
          "defaults are kept for settings that are not given");
    check(s.data_file.empty(), "no data file by default");
  }

  // The annotated sample file.
  {
    aa_settings s = defaults();
    std::string error;
    check(aa_read_settings_file(
              AA_SOURCE_DIR "/input_files/ska_test_file.toml", s, error),
          "sample file parses: " + error);
    check(s.ddtr_plan.range() == 8 && s.flags.nRanges == 8,
          "sample file has 8 DM ranges");
    check(s.ddtr_plan.user_dm(7).low == 2000.0f &&
              s.ddtr_plan.user_dm(7).inBin == 8,
          "last DM range of the sample file");
    check(s.pipeline.count(component::analysis) == 1 &&
              s.pipeline.count(component::periodicity) == 0,
          "analysis enabled, periodicity disabled");
    check(s.options.count(component_option::candidate_algorithm) == 1 &&
              s.flags.candidate_algorithm == 1,
          "threshold candidate algorithm");
    check(s.options.count(component_option::output_DDTR_normalization) == 1,
          "output normalization enabled");
    check(s.flags.sigma_cutoff == 6.0f && s.flags.sigma_constant == 3.0f,
          "sigma settings of the sample file");
    const char* home = std::getenv("HOME");
    check(home && s.data_file == std::string(home) + "/ska-mid-b2.fil",
          "~ in input.file is expanded");

    // Writing and reading the settings again gives the same settings.
    const std::string written = aa_settings_to_toml(s);
    check(written.find("step = 0.1 }") != std::string::npos,
          "float settings are written without rounding noise");
    aa_settings again = defaults();
    check(aa_parse_settings(written, "written.toml", again, error),
          "written settings parse again: " + error);
    check(aa_settings_to_toml(again) == written,
          "settings survive writing and reading");
  }

  // Choices and options.
  {
    aa_settings s = defaults();
    std::string error;
    check(aa_parse_settings(minimal + R"(
[dedispersion.ranges_extra]
)",
                            "x.toml",
                            s,
                            error) == false,
          "unknown sub-table of dedispersion is rejected");
    s = defaults();
    check(aa_parse_settings(R"(
[dedispersion]
ranges = [ { low = 0, high = 100, step = 0.5, in_bin = 2, out_bin = 2 } ]
zero_dm = "with_outliers"
[analysis]
enabled = true
candidate_algorithm = "peak_filtering"
[fdas]
enabled = true
norm = true
[rfi]
host = true
)",
                            "x.toml",
                            s,
                            error),
          "choices parse: " + error);
    check(s.options.count(component_option::zero_dm_with_outliers) == 1 &&
              s.options.count(component_option::zero_dm) == 0,
          "zero_dm = with_outliers");
    check(s.flags.candidate_algorithm == 2 &&
              s.options.count(component_option::candidate_filtering) == 1,
          "candidate_algorithm = peak_filtering");
    check(s.pipeline.count(component::fdas) == 1 &&
              s.options.count(component_option::fdas_norm) == 1,
          "fdas enabled with normalisation");
    check(s.flags.rfi, "host RFI enabled");
  }

  // Errors.
  expect_error(minimal + "[analysis]\nsigma_cutof = 5\n",
               "test.toml:5:1: unknown setting 'analysis.sigma_cutof'",
               "misspelt key");
  expect_error(minimal + "[analysis]\nsigma_cutoff = \"five\"\n",
               "'analysis.sigma_cutoff' must be a number",
               "wrong type");
  expect_error(minimal + "[periodicity]\nharmonics = 2.5\n",
               "'periodicity.harmonics' must be an integer",
               "float for integer setting");
  expect_error(minimal + "[device]\nid = -1\n",
               "'device.id' must be at least 0",
               "negative device id");
  expect_error(
      minimal + "[analysis]\ncandidate_algorithm = \"best\"\n",
      "must be one of \"peak_find\", \"threshold\", \"peak_filtering\"",
      "invalid choice");
  expect_error("[analysis]\nenabled = true\n",
               "[dedispersion] with at least one entry in 'ranges' is required",
               "missing dedispersion table");
  expect_error("[dedispersion]\nzero_dm = \"none\"\n",
               "'dedispersion.ranges' is required",
               "missing ranges");
  expect_error(
      "[dedispersion]\nranges = [ { low = 10, high = 5, step = 1 } ]\n",
      "needs low < high and step > 0",
      "invalid range");
  expect_error("[dedispersion]\nranges = [ { low = 0, step = 1 } ]\n",
               "'dedispersion.ranges[0].high' is required",
               "incomplete range");
  expect_error(minimal + "[telescope]\nname = \"x\"\n",
               "unknown setting 'telescope'",
               "unknown table");
  expect_error("analysis = true\n" + minimal,
               "'analysis' must be a table",
               "value instead of table");
  expect_error("[dedispersion\n", "test.toml:1:", "syntax error with location");
  expect_error(minimal +
                   "[input]\nfile = \"$(touch /tmp/aa-should-not-exist)\"\n",
               "could not expand 'input.file'",
               "command substitution is refused");

  // The former plain text format is recognised and explained.
  {
    const std::string path = "test_settings_legacy.txt";
    {
      std::ofstream out(path);
      out << "range 0 150 0.1 1 1\nsigma_cutoff 6\nanalysis\n";
    }
    aa_settings s = defaults();
    std::string error;
    check(!aa_read_settings_file(path, s, error), "legacy file is rejected");
    check(error.find("plain text input file format is no longer supported") !=
              std::string::npos,
          "legacy file error explains the new format");
    std::remove(path.c_str());

    // A TOML file with an error is not mistaken for the old format.
    {
      std::ofstream out(path);
      out << minimal << "[analysis]\nsigma_cutof = 5\n";
    }
    s = defaults();
    check(!aa_read_settings_file(path, s, error), "invalid TOML is rejected");
    check(error.find("no longer supported") == std::string::npos,
          "TOML errors do not mention the old format");
    std::remove(path.c_str());
  }

  // Path expansion.
  {
    std::string expanded;
    setenv("AA_TEST_DIR", "/data", 1);
    check(aa_expand_path("$AA_TEST_DIR/obs.fil", expanded) &&
              expanded == "/data/obs.fil",
          "environment variables are expanded");
  }

  if(failures == 0) {
    std::cout << "Test passed" << std::endl;
    return 0;
  }
  std::cout << "Test failed with " << failures << " failures" << std::endl;
  return 1;
}
