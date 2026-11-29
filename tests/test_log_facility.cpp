/**
 * CPU-only test of the logging facility in aa_log.hpp: run-time level,
 * log file, quiet console and level names.
 */
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "aa_log.hpp"

using namespace astroaccelerate;

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
  if(!condition) {
    std::cout << "FAILED: " << what << std::endl;
    ++failures;
  }
}

std::string read_file(const std::string& path) {
  std::ifstream     in(path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

} // namespace

int main() {
  std::cout << "Running test_log_facility" << std::endl;
  const std::string path = "test_log_facility.log";
  std::remove(path.c_str());

  // Level names
  log_level level = log_level::notice;
  check(log_level_from_string("WARNING", level) && level == log_level::warning,
        "level names are parsed case-insensitively");
  check(!log_level_from_string("verbose", level) && level == log_level::warning,
        "unknown level names are rejected");
  for(log_level l : {log_level::dev_debug,
                     log_level::debug,
                     log_level::notice,
                     log_level::warning,
                     log_level::error}) {
    log_level parsed = log_level::error;
    check(log_level_from_string(log_level_name(l), parsed) && parsed == l,
          "log_level_name and log_level_from_string round-trip");
  }

  // Default: everything is logged
  check(get_log_level() == log_level::dev_debug, "default level is dev_debug");
  check(log_enabled(log_level::dev_debug), "dev_debug enabled by default");

  // Log file and level filtering
  check(set_log_file(path), "log file can be opened");
  set_log_level(log_level::notice);
  check(!log_enabled(log_level::debug), "debug disabled at level notice");
  check(log_enabled(log_level::warning), "warning enabled at level notice");
  LOG(log_level::debug, "message-below-threshold");
  LOG(log_level::notice, "message-notice");
  LOG(log_level::error, std::string("message-") + "error");

  // Quiet console does not affect the file
  set_log_quiet(true);
  LOG(log_level::notice, "message-quiet-notice");
  set_log_quiet(false);
  check(set_log_file(""), "log file can be closed");
  LOG(log_level::notice, "message-after-close");

  const std::string contents = read_file(path);
  check(contents.find("message-below-threshold") == std::string::npos,
        "messages below the level are not written");
  check(contents.find("[NOTICE] message-notice") != std::string::npos,
        "notice messages are written with the AstroAccelerate level name");
  check(contents.find("[ERROR] message-error") != std::string::npos,
        "error messages are written");
  check(contents.find("message-quiet-notice") != std::string::npos,
        "quiet console still writes to the log file");
  check(contents.find("message-after-close") == std::string::npos,
        "nothing is written after the log file is closed");
  check(!set_log_file("/nonexistent-directory/x.log"),
        "an invalid log file path is reported");
  std::remove(path.c_str());

  if(failures == 0) {
    std::cout << "Test passed" << std::endl;
    return 0;
  }
  std::cout << "Test failed with " << failures << " failures" << std::endl;
  return 1;
}
