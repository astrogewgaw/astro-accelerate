#include "aa_settings.hpp"

#include <wordexp.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <regex>
#include <set>
#include <sstream>

#include <toml++/toml.hpp>

namespace astroaccelerate {

namespace {

using component        = aa_pipeline::component;
using component_option = aa_pipeline::component_option;

/** \brief "source:line:column" of a source region, for error messages. */
std::string where(const toml::source_region& src) {
  std::ostringstream os;
  if(src.path)
    os << *src.path << ":";
  os << src.begin.line << ":" << src.begin.column;
  return os.str();
}

/** \brief "source:line:column" of a node, for error messages. */
std::string where(const toml::node& node) { return where(node.source()); }

/**
 * \brief Reads the keys of one table and reports unknown keys and values of
 * the wrong type.
 */
class table_reader
{
public:
  table_reader(const toml::table&        table,
               std::string               path,
               std::vector<std::string>& errors) :
      m_table(table), m_path(std::move(path)), m_errors(errors) {}

  ~table_reader() {
    for(auto&& [key, node] : m_table) {
      (void)node;
      if(m_known.count(std::string(key.str())) == 0) {
        m_errors.push_back(where(key.source()) + ": unknown setting '" +
                           name(key.str()) + "'");
      }
    }
  }

  table_reader(const table_reader&)            = delete;
  table_reader& operator=(const table_reader&) = delete;

  /** \brief Returns the node of a key, or nullptr if the key is absent. */
  const toml::node* find(const std::string& key) {
    m_known.insert(key);
    return m_table.get(key);
  }

  void get(const std::string& key, bool& out) {
    if(const toml::node* node = find(key)) {
      if(auto v = node->value_exact<bool>())
        out = *v;
      else
        type_error(*node, key, "a boolean (true or false)");
    }
  }

  void get(const std::string& key, float& out) {
    if(const toml::node* node = find(key)) {
      // Integers are accepted for floating point settings.
      if(node->is_number())
        out = static_cast<float>(*node->value<double>());
      else
        type_error(*node, key, "a number");
    }
  }

  void get(const std::string& key, int& out, const int minimum) {
    if(const toml::node* node = find(key)) {
      auto v = node->value_exact<int64_t>();
      if(!v) {
        type_error(*node, key, "an integer");
      }
      else if(*v < minimum || *v > std::numeric_limits<int>::max()) {
        m_errors.push_back(where(*node) + ": '" + name(key) +
                           "' must be at least " + std::to_string(minimum));
      }
      else {
        out = static_cast<int>(*v);
      }
    }
  }

  void get(const std::string& key, std::string& out) {
    if(const toml::node* node = find(key)) {
      if(auto v = node->value_exact<std::string>())
        out = *v;
      else
        type_error(*node, key, "a string");
    }
  }

  /** \brief Read a string that must be one of the allowed values. */
  void get_choice(const std::string&              key,
                  std::string&                    out,
                  const std::vector<std::string>& allowed) {
    const toml::node* node = m_table.get(key);
    std::string       value;
    get(key, value);
    if(!node || value.empty())
      return;
    if(std::find(allowed.begin(), allowed.end(), value) == allowed.end()) {
      std::string list;
      for(const auto& a : allowed)
        list += (list.empty() ? "\"" : ", \"") + a + "\"";
      m_errors.push_back(where(*node) + ": '" + name(key) +
                         "' must be one of " + list + ", not \"" + value +
                         "\"");
      return;
    }
    out = value;
  }

  /** \brief Set or remove a component option from a boolean setting. */
  void get_option(const std::string&            key,
                  aa_pipeline::pipeline_option& options,
                  const component_option        option) {
    bool enabled = options.count(option) > 0;
    get(key, enabled);
    if(enabled)
      options.insert(option);
    else
      options.erase(option);
  }

  /** \brief Add or remove a component from a boolean setting. */
  void get_component(const std::string&     key,
                     aa_pipeline::pipeline& pipeline,
                     const component        c) {
    bool enabled = pipeline.count(c) > 0;
    get(key, enabled);
    if(enabled)
      pipeline.insert(c);
    else
      pipeline.erase(c);
  }

  const std::string& path() const { return m_path; }

  std::string name(std::string_view key) const {
    return m_path.empty() ? std::string(key) : m_path + "." + std::string(key);
  }

private:
  void type_error(const toml::node&  node,
                  const std::string& key,
                  const char*        expected) {
    m_errors.push_back(where(node) + ": '" + name(key) + "' must be " +
                       expected);
  }

  const toml::table&        m_table;
  std::string               m_path;
  std::vector<std::string>& m_errors;
  std::set<std::string>     m_known;
};

/** \brief Returns the sub-table for a key, or nullptr if absent or invalid. */
const toml::table* sub_table(table_reader&             parent,
                             const std::string&        key,
                             std::vector<std::string>& errors) {
  const toml::node* node = parent.find(key);
  if(!node)
    return nullptr;
  if(!node->is_table()) {
    errors.push_back(where(*node) + ": '" + parent.name(key) +
                     "' must be a table");
    return nullptr;
  }
  return node->as_table();
}

void read_dm_ranges(const toml::node&         node,
                    aa_settings&              s,
                    std::vector<std::string>& errors) {
  const toml::array* ranges = node.as_array();
  if(!ranges || ranges->empty()) {
    errors.push_back(where(node) +
                     ": 'dedispersion.ranges' must be a non-empty array of "
                     "tables");
    return;
  }
  aa_ddtr_plan plan;
  plan.set_power(s.ddtr_plan.power());
  for(size_t i = 0; i < ranges->size(); i++) {
    const toml::node& entry = *ranges->get(i);
    if(!entry.is_table()) {
      errors.push_back(where(entry) + ": 'dedispersion.ranges' entries must "
                                      "be tables with low, high, step, in_bin "
                                      "and out_bin");
      continue;
    }
    table_reader     r(*entry.as_table(),
                       "dedispersion.ranges[" + std::to_string(i) + "]",
                       errors);
    aa_ddtr_plan::dm dm = {0.0f, 0.0f, 0.0f, 1, 1};
    for(const char* required : {"low", "high", "step"}) {
      if(!entry.as_table()->contains(required)) {
        errors.push_back(where(entry) + ": '" + r.name(required) +
                         "' is required");
      }
    }
    r.get("low", dm.low);
    r.get("high", dm.high);
    r.get("step", dm.step);
    r.get("in_bin", dm.inBin, 1);
    r.get("out_bin", dm.outBin, 1);
    if(dm.high <= dm.low || dm.step <= 0.0f) {
      errors.push_back(where(entry) + ": '" + r.path() +
                       "' needs low < high and step > 0");
    }
    plan.add_dm(dm);
  }
  s.ddtr_plan     = plan;
  s.flags.nRanges = static_cast<int>(ranges->size());
}

void read_settings(const toml::table&        root,
                   aa_settings&              s,
                   std::vector<std::string>& errors) {
  table_reader top(root, "", errors);
  s.pipeline.insert(component::dedispersion); // always performed

  if(const toml::table* t = sub_table(top, "input", errors)) {
    table_reader r(*t, "input", errors);
    std::string  file;
    r.get("file", file);
    if(!file.empty()) {
      if(!aa_expand_path(file, s.data_file)) {
        errors.push_back(where(*t->get("file")) +
                         ": could not expand 'input.file' (\"" + file + "\")");
      }
    }
  }

  if(const toml::table* t = sub_table(top, "device", errors)) {
    table_reader r(*t, "device", errors);
    r.get("id", s.flags.selected_card_id, 0);
  }

  const toml::table* dedispersion = sub_table(top, "dedispersion", errors);
  if(!dedispersion) {
    errors.push_back(root.source().path
                         ? *root.source().path + ": [dedispersion] with at "
                                                 "least one entry in 'ranges' "
                                                 "is required"
                         : "[dedispersion] with at least one entry in "
                           "'ranges' is required");
  }
  else {
    table_reader r(*dedispersion, "dedispersion", errors);
    if(const toml::node* ranges = r.find("ranges"))
      read_dm_ranges(*ranges, s, errors);
    else
      errors.push_back(where(*dedispersion) +
                       ": 'dedispersion.ranges' is required");
    if(dedispersion->contains("power")) {
      r.get("power", s.flags.power);
      s.ddtr_plan.set_power(s.flags.power);
    }

    std::string zero_dm =
        s.options.count(component_option::zero_dm)
            ? "zero_dm"
            : (s.options.count(component_option::zero_dm_with_outliers)
                   ? "with_outliers"
                   : "none");
    r.get_choice("zero_dm", zero_dm, {"none", "zero_dm", "with_outliers"});
    s.options.erase(component_option::zero_dm);
    s.options.erase(component_option::zero_dm_with_outliers);
    if(zero_dm == "zero_dm")
      s.options.insert(component_option::zero_dm);
    if(zero_dm == "with_outliers")
      s.options.insert(component_option::zero_dm_with_outliers);

    r.get_option("input_normalization",
                 s.options,
                 component_option::input_DDTR_normalization);
    r.get_option("output_normalization",
                 s.options,
                 component_option::output_DDTR_normalization);
    r.get_option(
        "bandpass_average", s.options, component_option::set_bandpass_average);
    r.get_option(
        "copy_to_host", s.options, component_option::copy_ddtr_data_to_host);
    r.get_option("output_dmt", s.options, component_option::output_dmt);
    r.get_option("dered", s.options, component_option::dered);
    bool failsafe = s.flags.failsafe != 0;
    r.get("failsafe", failsafe);
    s.flags.failsafe = failsafe ? 1 : 0;
  }

  if(const toml::table* t = sub_table(top, "rfi", errors)) {
    table_reader r(*t, "rfi", errors);
    r.get("host", s.flags.rfi);
    r.get_option("gpu", s.options, component_option::old_rfi);
  }

  if(const toml::table* t = sub_table(top, "analysis", errors)) {
    table_reader r(*t, "analysis", errors);
    r.get_component("enabled", s.pipeline, component::analysis);
    r.get("sigma_cutoff", s.flags.sigma_cutoff);
    r.get("max_boxcar_width_in_sec", s.flags.max_boxcar_width_in_sec);
    const std::vector<std::string> algorithms = {
        "peak_find", "threshold", "peak_filtering"};
    std::string algorithm =
        algorithms.at(std::clamp(s.flags.candidate_algorithm, 0, 2));
    r.get_choice("candidate_algorithm", algorithm, algorithms);
    s.options.erase(component_option::candidate_algorithm);
    s.options.erase(component_option::candidate_filtering);
    if(algorithm == "threshold") {
      s.flags.candidate_algorithm = 1;
      s.options.insert(component_option::candidate_algorithm);
    }
    else if(algorithm == "peak_filtering") {
      s.flags.candidate_algorithm = 2;
      s.options.insert(component_option::candidate_filtering);
    }
    else {
      s.flags.candidate_algorithm = 0;
    }
  }

  if(const toml::table* t = sub_table(top, "noise", errors)) {
    table_reader r(*t, "noise", errors);
    r.get("sigma_constant", s.flags.sigma_constant);
    r.get_option(
        "msd_baseline_noise", s.options, component_option::msd_baseline_noise);
  }

  if(const toml::table* t = sub_table(top, "periodicity", errors)) {
    table_reader r(*t, "periodicity", errors);
    r.get_component("enabled", s.pipeline, component::periodicity);
    r.get("sigma_cutoff", s.flags.periodicity_sigma_cutoff);
    r.get("harmonics", s.flags.periodicity_nHarmonics, 1);
  }

  if(const toml::table* t = sub_table(top, "fdas", errors)) {
    table_reader r(*t, "fdas", errors);
    r.get_component("enabled", s.pipeline, component::fdas);
    r.get_option("custom_fft", s.options, component_option::fdas_custom_fft);
    r.get_option("inbin", s.options, component_option::fdas_inbin);
    r.get_option("norm", s.options, component_option::fdas_norm);
    r.get_option(
        "output_ffdot_plan", s.options, component_option::output_ffdot_plan);
    r.get_option("output_list", s.options, component_option::output_fdas_list);
  }

  if(const toml::table* t = sub_table(top, "jerk", errors)) {
    table_reader r(*t, "jerk", errors);
    r.get_component("enabled", s.pipeline, component::jerk);
    r.get("z_max", s.flags.z_max);
    r.get("z_step", s.flags.z_step);
    r.get("w_max", s.flags.w_max);
    r.get("w_step", s.flags.w_step);
  }

  if(const toml::table* t = sub_table(top, "debug", errors)) {
    table_reader r(*t, "debug", errors);
    auto         has_debug = [&s](aa_pipeline::debug d) {
      return std::find(s.flags.user_debug.begin(),
                       s.flags.user_debug.end(),
                       d) != s.flags.user_debug.end();
    };
    bool debug    = has_debug(aa_pipeline::debug::debug);
    bool analysis = has_debug(aa_pipeline::debug::analysis);
    r.get("enabled", debug);
    r.get("analysis", analysis);
    s.flags.user_debug.clear();
    if(debug)
      s.flags.user_debug.push_back(aa_pipeline::debug::debug);
    if(analysis)
      s.flags.user_debug.push_back(aa_pipeline::debug::analysis);
    r.get_option(
        "timelog_to_file", s.options, component_option::timelog_export_to_file);
  }
}

/**
 * \brief Convert a float setting to double for writing, using the shortest
 * decimal representation of the float (0.1f is written as 0.1, not as
 * 0.10000000149011612).
 */
double tidy(const float value) {
  char buffer[64];
  auto result = std::to_chars(buffer, buffer + sizeof(buffer) - 1, value);
  *result.ptr = '\0';
  return std::strtod(buffer, nullptr);
}

/** \brief Returns true if the text looks like the former plain text format. */
bool looks_like_legacy_format(const std::string& text) {
  static const std::regex legacy_range(R"((^|\n)[ \t]*-?range[ \t]+[-+0-9.])");
  return std::regex_search(text, legacy_range);
}

std::string join(const std::vector<std::string>& lines) {
  std::string out;
  for(const auto& l : lines)
    out += (out.empty() ? "" : "\n") + l;
  return out;
}

} // namespace

bool aa_expand_path(const std::string& path, std::string& expanded) {
  wordexp_t words;
  // WRDE_NOCMD: never run commands embedded in a settings file.
  if(wordexp(path.c_str(), &words, WRDE_NOCMD) != 0)
    return false;
  const bool ok = words.we_wordc == 1;
  if(ok)
    expanded = words.we_wordv[0];
  wordfree(&words);
  return ok;
}

bool aa_parse_settings(const std::string& toml_text,
                       const std::string& source_name,
                       aa_settings&       settings,
                       std::string&       error) {
  toml::table root;
  try {
    root = toml::parse(toml_text, source_name);
  }
  catch(const toml::parse_error& e) {
    std::ostringstream os;
    os << source_name << ":" << e.source().begin.line << ":"
       << e.source().begin.column << ": " << e.description();
    error = os.str();
    return false;
  }

  aa_settings              result = settings;
  std::vector<std::string> errors;
  read_settings(root, result, errors);
  if(!errors.empty()) {
    error = join(errors);
    return false;
  }
  settings = result;
  return true;
}

bool aa_read_settings_file(const std::string& path,
                           aa_settings&       settings,
                           std::string&       error) {
  std::ifstream in(path);
  if(!in) {
    error = "Cannot open settings file \"" + path + "\"";
    return false;
  }
  std::stringstream buffer;
  buffer << in.rdbuf();
  if(!aa_parse_settings(buffer.str(), path, settings, error)) {
    // Point users of the former plain text format to the new one.
    if(looks_like_legacy_format(buffer.str())) {
      error += "\nThe plain text input file format is no longer supported; "
               "settings are now written in TOML. See the .toml files in "
               "input_files/ for examples.";
    }
    return false;
  }
  return true;
}

std::string aa_settings_to_toml(const aa_settings& s) {
  auto has       = [&s](component_option o) { return s.options.count(o) > 0; };
  auto enabled   = [&s](component c) { return s.pipeline.count(c) > 0; };
  auto has_debug = [&s](aa_pipeline::debug d) {
    return std::find(s.flags.user_debug.begin(), s.flags.user_debug.end(), d) !=
           s.flags.user_debug.end();
  };

  toml::table root;
  if(!s.data_file.empty())
    root.insert("input", toml::table{{"file", s.data_file}});
  root.insert("device", toml::table{{"id", s.flags.selected_card_id}});

  toml::array ranges;
  for(size_t i = 0; i < s.ddtr_plan.range(); i++) {
    const aa_ddtr_plan::dm dm = s.ddtr_plan.user_dm(i);
    toml::table            range{{"low", tidy(dm.low)},
                                 {"high", tidy(dm.high)},
                                 {"step", tidy(dm.step)},
                                 {"in_bin", dm.inBin},
                                 {"out_bin", dm.outBin}};
    range.is_inline(true);
    ranges.push_back(std::move(range));
  }
  const char* zero_dm =
      has(component_option::zero_dm)
          ? "zero_dm"
          : (has(component_option::zero_dm_with_outliers) ? "with_outliers"
                                                          : "none");
  root.insert(
      "dedispersion",
      toml::table{
          {"ranges", std::move(ranges)},
          {"power", tidy(s.ddtr_plan.power())},
          {"zero_dm", zero_dm},
          {"input_normalization",
           has(component_option::input_DDTR_normalization)},
          {"output_normalization",
           has(component_option::output_DDTR_normalization)},
          {"bandpass_average", has(component_option::set_bandpass_average)},
          {"copy_to_host", has(component_option::copy_ddtr_data_to_host)},
          {"output_dmt", has(component_option::output_dmt)},
          {"dered", has(component_option::dered)},
          {"failsafe", s.flags.failsafe != 0},
      });
  root.insert("rfi",
              toml::table{{"host", s.flags.rfi},
                          {"gpu", has(component_option::old_rfi)}});
  const char* algorithm =
      s.flags.candidate_algorithm == 1
          ? "threshold"
          : (s.flags.candidate_algorithm == 2 ? "peak_filtering" : "peak_find");
  root.insert("analysis",
              toml::table{{"enabled", enabled(component::analysis)},
                          {"sigma_cutoff", tidy(s.flags.sigma_cutoff)},
                          {"max_boxcar_width_in_sec",
                           tidy(s.flags.max_boxcar_width_in_sec)},
                          {"candidate_algorithm", algorithm}});
  root.insert("noise",
              toml::table{{"sigma_constant", tidy(s.flags.sigma_constant)},
                          {"msd_baseline_noise",
                           has(component_option::msd_baseline_noise)}});
  root.insert(
      "periodicity",
      toml::table{{"enabled", enabled(component::periodicity)},
                  {"sigma_cutoff", tidy(s.flags.periodicity_sigma_cutoff)},
                  {"harmonics", s.flags.periodicity_nHarmonics}});
  root.insert(
      "fdas",
      toml::table{
          {"enabled", enabled(component::fdas)},
          {"custom_fft", has(component_option::fdas_custom_fft)},
          {"inbin", has(component_option::fdas_inbin)},
          {"norm", has(component_option::fdas_norm)},
          {"output_ffdot_plan", has(component_option::output_ffdot_plan)},
          {"output_list", has(component_option::output_fdas_list)}});
  root.insert("jerk",
              toml::table{{"enabled", enabled(component::jerk)},
                          {"z_max", tidy(s.flags.z_max)},
                          {"z_step", tidy(s.flags.z_step)},
                          {"w_max", tidy(s.flags.w_max)},
                          {"w_step", tidy(s.flags.w_step)}});
  root.insert("debug",
              toml::table{{"enabled", has_debug(aa_pipeline::debug::debug)},
                          {"analysis", has_debug(aa_pipeline::debug::analysis)},
                          {"timelog_to_file",
                           has(component_option::timelog_export_to_file)}});

  std::ostringstream os;
  os << root << "\n";
  return os.str();
}

} // namespace astroaccelerate
