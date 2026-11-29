#include "aa_log.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <memory>
#include <mutex>

#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace astroaccelerate {

namespace {

spdlog::level::level_enum to_spdlog(const log_level level) {
  switch(level) {
  case log_level::dev_debug:
    return spdlog::level::trace;
  case log_level::debug:
    return spdlog::level::debug;
  case log_level::notice:
    return spdlog::level::info;
  case log_level::warning:
    return spdlog::level::warn;
  case log_level::error:
    return spdlog::level::err;
  }
  return spdlog::level::info;
}

/** \brief Pattern flag %* that prints the AstroAccelerate name of a level. */
class level_name_flag : public spdlog::custom_flag_formatter
{
public:
  void format(const spdlog::details::log_msg& msg,
              const std::tm&,
              spdlog::memory_buf_t& dest) override {
    std::string_view name;
    switch(msg.level) {
    case spdlog::level::trace:
      name = "DEV_DEBUG";
      break;
    case spdlog::level::debug:
      name = "DEBUG";
      break;
    case spdlog::level::info:
      name = "NOTICE";
      break;
    case spdlog::level::warn:
      name = "WARNING";
      break;
    case spdlog::level::err:
      name = "ERROR";
      break;
    default:
      name = "LOG";
      break;
    }
    dest.append(name.data(), name.data() + name.size());
  }

  std::unique_ptr<custom_flag_formatter> clone() const override {
    return std::make_unique<level_name_flag>();
  }
};

std::unique_ptr<spdlog::formatter> make_formatter() {
  auto formatter = std::make_unique<spdlog::pattern_formatter>();
  formatter->add_flag<level_name_flag>('*').set_pattern(
      "[%Y-%m-%d %H:%M:%S.%e] [%^%*%$] %v");
  return formatter;
}

/** \brief The logger and its sinks; created on first use. */
class log_backend
{
public:
  static log_backend& instance() {
    static log_backend backend;
    return backend;
  }

  void write(const log_level level, const std::string& message) {
    m_logger->log(to_spdlog(level), message);
  }

  void set_level(const log_level level) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_level = level;
    apply_levels();
  }

  log_level level() const { return m_level.load(); }

  bool set_file(const std::string& path) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if(m_file_sink) {
      auto& sinks = m_logger->sinks();
      sinks.erase(std::remove(sinks.begin(), sinks.end(), m_file_sink),
                  sinks.end());
      m_file_sink.reset();
    }
    if(path.empty())
      return true;
    try {
      m_file_sink =
          std::make_shared<spdlog::sinks::basic_file_sink_mt>(path, false);
    }
    catch(const spdlog::spdlog_ex&) {
      return false;
    }
    m_file_sink->set_formatter(make_formatter());
    m_logger->sinks().push_back(m_file_sink);
    apply_levels();
    return true;
  }

  void set_quiet(const bool quiet) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_quiet = quiet;
    apply_levels();
  }

private:
  log_backend() {
    m_console_sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    m_console_sink->set_formatter(make_formatter());
    m_logger =
        std::make_shared<spdlog::logger>("astroaccelerate", m_console_sink);
    m_logger->flush_on(spdlog::level::trace);
    apply_levels();
  }

  /** \brief Set the sink levels from the selected level and quiet flag. */
  void apply_levels() {
    const auto level = to_spdlog(m_level.load());
    m_logger->set_level(level);
    m_console_sink->set_level(m_quiet ? std::max(level, spdlog::level::warn)
                                      : level);
    if(m_file_sink)
      m_file_sink->set_level(level);
  }

  std::mutex                      m_mutex;
  std::atomic<log_level>          m_level{log_level::dev_debug};
  bool                            m_quiet = false;
  std::shared_ptr<spdlog::logger> m_logger;
  std::shared_ptr<spdlog::sinks::stderr_color_sink_mt> m_console_sink;
  std::shared_ptr<spdlog::sinks::basic_file_sink_mt>   m_file_sink;
};

} // namespace

bool log_enabled(const log_level level) {
  return level >= log_backend::instance().level();
}

void log_write(const log_level level, const std::string& message) {
  log_backend::instance().write(level, message);
}

void set_log_level(const log_level level) {
  log_backend::instance().set_level(level);
}

log_level get_log_level() { return log_backend::instance().level(); }

bool set_log_file(const std::string& path) {
  return log_backend::instance().set_file(path);
}

void set_log_quiet(const bool quiet) {
  log_backend::instance().set_quiet(quiet);
}

std::string log_level_name(const log_level level) {
  switch(level) {
  case log_level::dev_debug:
    return "dev_debug";
  case log_level::debug:
    return "debug";
  case log_level::notice:
    return "notice";
  case log_level::warning:
    return "warning";
  case log_level::error:
    return "error";
  }
  return "notice";
}

bool log_level_from_string(const std::string& name, log_level& level) {
  std::string lower(name);
  std::transform(
      lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
      });
  for(log_level l : {log_level::dev_debug,
                     log_level::debug,
                     log_level::notice,
                     log_level::warning,
                     log_level::error}) {
    if(lower == log_level_name(l)) {
      level = l;
      return true;
    }
  }
  return false;
}

} // namespace astroaccelerate
