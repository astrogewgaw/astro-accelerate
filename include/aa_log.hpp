#ifndef ASTRO_ACCELERATE_AA_LOG_HPP
#define ASTRO_ACCELERATE_AA_LOG_HPP

#include <string>

/**
 * \file aa_log.hpp
 * \brief Logging facility of AstroAccelerate.
 *
 * \details Messages are logged with the LOG(level, message) macro. The
 * messages are written by spdlog (https://github.com/gabime/spdlog), which is
 * only used in src/aa_log.cpp, so this header can be included from CUDA
 * sources. Logging is thread-safe.
 *
 * By default all messages are written to the console (stderr). The minimum
 * level, an additional log file and a quiet console can be selected at run
 * time with set_log_level(), set_log_file() and set_log_quiet(). Logging can
 * also be removed at compile time, see LOG_ENABLE and LOG_THRESHOLD.
 */

namespace astroaccelerate {

/**
 * \brief Preprocessor definition defined by CMake to check whether any CMake
 * overrides should apply.
 * \details If 0 then LOG_ENABLE is set to 0 and all logs are disabled.
 * \details If 1 then LOG_ENABLE is set to 1 and logging is enabled for all logs
 * above the LOG_THRESHOLD (defined further down).
 */
#ifdef ASTRO_ACCELERATE_LOGGING_FACILITY_ENABLE
#if ASTRO_ACCELERATE_LOGGING_FACILITY_ENABLE
#define LOG_ENABLE 1 /** \brief Enable logging. */
#else
#define LOG_ENABLE 0 /** \brief Disable logging. */
#endif
#else
/** \brief If ASTRO_ACCELERATE_LOGGING_FACILITY_ENABLE was not defined (e.g.
 * because the build system uses make and not cmake), then enable logging by
 * default. */
#define LOG_ENABLE 1
#endif

/**
 * \enum log_level
 * \brief Contains the log levels.
 **/
enum class log_level : int {
  dev_debug = 0, /** \brief dev_debug Developer debugging information. */
  debug,         /** \brief User debugging information. */
  notice,        /** \brief Informational notices. */
  warning,       /** \brief Behaviour that does not terminate execution. */
  error          /** \brief Behaviour that terminates execution. */
};

/** \brief Defines the LOG_THRESHOLD minimum level for logs to be compiled in at
 * all. Messages below the run-time level (set_log_level()) are not written
 * either.
 */
#ifndef LOG_THRESHOLD
#define LOG_THRESHOLD log_level::dev_debug
#endif

/** \brief Returns true if messages of the given level are currently written. */
bool log_enabled(log_level level);

/** \brief Write a message with the given level (thread-safe). */
void log_write(log_level level, const std::string& message);

/**
 * \brief Set the minimum level of the messages that are written.
 * \details The default is log_level::dev_debug, i.e. all messages.
 */
void set_log_level(log_level level);

/** \brief Returns the minimum level of the messages that are written. */
log_level get_log_level();

/**
 * \brief Additionally write all log messages to a file.
 * \details The file is appended to. An empty path stops logging to a file.
 * \returns false if the file could not be opened.
 */
bool set_log_file(const std::string& path);

/**
 * \brief Quiet console output.
 * \details If quiet is true, only warnings and errors are written to the
 * console. A log file (see set_log_file()) still receives all messages of the
 * selected level.
 */
void set_log_quiet(bool quiet);

/** \brief Name of a log level as used by log_level_from_string(). */
std::string log_level_name(log_level level);

/**
 * \brief Convert a name (dev_debug, debug, notice, warning or error, case
 * insensitive) into a log level.
 * \returns false if the name is unknown; level is then unchanged.
 */
bool log_level_from_string(const std::string& name, log_level& level);

/** \brief Preprocessor macro that delegates and configures at compile time how
 * parameters of how the log message is logged. */
#define LOG(level, msg)                                                      \
  if(LOG_ENABLE == 0)                                                        \
    ;                                                                        \
  else if((level) < LOG_THRESHOLD || !::astroaccelerate::log_enabled(level)) \
    ;                                                                        \
  else                                                                       \
    ::astroaccelerate::log_write((level), (msg));

} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_LOG_HPP
