#include "aa_timelog.hpp"

namespace astroaccelerate {
TimeLog::maptype TimeLog::pattern;
std::mutex       TimeLog::pattern_mutex;
} // namespace astroaccelerate
