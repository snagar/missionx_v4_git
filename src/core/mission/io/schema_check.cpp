// =====================================================================================
// core/mission/io/schema_check.cpp
// Developer: Snagar.Dev
//
// Role:
//   Loads mission.schema.json and checks missions against it (see schema_check.hpp).
//   The validator's messages are reworded into Simple English, and its summary lines
//   ("no subschema has succeeded ...") are dropped when a clearer message exists.
//
// Flow inside this file:
//   load_cai() -> read external file -> try_load_cai() -> (on failure) built-in copy
//   validate_cai() -> collect_errors_cai (error handler) -> clean_up_cai() -> report
// =====================================================================================

#include "core/mission/io/schema_check.hpp"

#include <fstream>
#include <sstream>
#include <string_view>
#include <vector>

#include <nlohmann/json-schema.hpp>

#include "core/mission/types.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::mission::io
{
namespace
{

// One raw message from the validator.
struct raw_error
{
  std::string path;
  std::string text;
  std::string instance;   // the bad value, as JSON text
  std::string type_name;  // the bad value's JSON type
};

// collect_errors_cai
// Role: the validator calls error() for every problem; this keeps them all.
class collect_errors_cai : public nlohmann::json_schema::basic_error_handler
{
public:
  // Stores one problem.
  void error(const nlohmann::json::json_pointer& ptr, const nlohmann::json& inst, const std::string& message) override
  {
    basic_error_handler::error(ptr, inst, message);
    m_errors.push_back({ ptr.to_string(), message, inst.dump(), std::string(inst.type_name()) });
  }

  // All stored problems.
  const std::vector<raw_error>& errors_cai() const { return m_errors; }

private:
  std::vector<raw_error> m_errors;
};

// Reads a whole text file. Returns false when it cannot be opened.
bool read_file_cai(const std::filesystem::path& file, std::string& out)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
    return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  out = ss.str();
  return true;
}

// Removes "[combination: ... ] " prefixes from a validator message.
std::string strip_combination_cai(std::string text)
{
  const std::string_view tag = "[combination: ";
  while (text.rfind(tag, 0) == 0)
  {
    const auto end = text.find("] ");
    if (end == std::string::npos)
      break;
    text.erase(0, end + 2);
  }
  return text;
}

// Takes the text between the first pair of single quotes.
std::string quoted_cai(const std::string& text)
{
  const auto a = text.find('\'');
  if (a == std::string::npos)
    return {};
  const auto b = text.find('\'', a + 1);
  if (b == std::string::npos)
    return {};
  return text.substr(a + 1, b - a - 1);
}

// True for the validator's summary lines, which say less than the lines after them.
bool is_summary_cai(const std::string& text)
{
  return text.rfind("no subschema has succeeded", 0) == 0 || text.rfind("at least one subschema has failed", 0) == 0;
}

// Rewords one validator message into Simple English.
std::string reword_cai(const raw_error& e, const std::string& text)
{
  if (text.rfind("validation failed for additional property", 0) == 0)
    return "unknown key '" + quoted_cai(text) + "'";
  if (text.rfind("required property", 0) == 0)
    return "missing required key '" + quoted_cai(text) + "'";
  if (text == "instance not found in required enum")
    return "value " + e.instance + " is not one of the allowed values";
  if (text == "instance not const")
  {
    if (e.path == "/format")
      return "unknown format " + e.instance + " (this plugin reads format " + std::to_string(mx::mission::k_format_version) + ")";
    return "value " + e.instance + " is not the expected value";
  }
  if (text == "unexpected instance type")
    return "wrong type: got " + e.type_name;
  if (text == "instance does not match regex pattern: ^[a-z0-9_]+$")
    return "id " + e.instance + " must use only lowercase letters, digits and _";
  if (text.rfind("instance does not match regex pattern", 0) == 0)
    return "value " + e.instance + " does not match the pattern " + text.substr(text.find(':') + 2);
  return text;
}

// Cleans the raw list: rewords, drops summary lines that have a clearer line at the
// same path (or below it), and removes duplicates.
std::vector<check_result> clean_up_cai(const std::vector<raw_error>& raw)
{
  std::vector<check_result> out;

  for (std::size_t i = 0; i < raw.size(); ++i)
  {
    const std::string text = strip_combination_cai(raw[i].text);

    // step 1: drop a summary line when another line covers the same path
    if (is_summary_cai(text))
    {
      bool covered = false;
      for (std::size_t k = 0; k < raw.size() && !covered; ++k)
        if (k != i && raw[k].path.rfind(raw[i].path, 0) == 0 && !is_summary_cai(strip_combination_cai(raw[k].text)))
          covered = true;
      if (covered)
        continue;
    }

    // step 2: reword, then skip exact duplicates
    check_result r;
    r.level = severity::error;
    r.path  = raw[i].path.empty() ? "/" : raw[i].path;
    r.text  = is_summary_cai(text) ? "value does not match any allowed form" : reword_cai(raw[i], text);

    bool duplicate = false;
    for (const auto& seen : out)
      if (seen.path == r.path && seen.text == r.text)
        duplicate = true;
    if (!duplicate)
      out.push_back(std::move(r));
  }
  return out;
}

} // namespace


// Creates an empty checker. Call load_cai() before validate_cai().
schema_checker_cai::schema_checker_cai() = default;

// Frees the validator.
schema_checker_cai::~schema_checker_cai() = default;

// Tries to load one schema text. Returns an empty string on success, else the reason.
std::string schema_checker_cai::try_load_cai(const std::string& text)
{
  try
  {
    // step 1: parse the schema text
    nlohmann::json schema = nlohmann::json::parse(text, nullptr, true, true);

    // step 2: the schema must be for the format this plugin reads
    const auto* fmt = schema.contains("properties") && schema["properties"].contains("format")
                        ? &schema["properties"]["format"]
                        : nullptr;
    if (fmt == nullptr || !fmt->contains("const") || (*fmt)["const"] != mx::mission::k_format_version)
      return "the schema is not for format " + std::to_string(mx::mission::k_format_version);

    // step 3: build the validator
    auto validator = std::make_unique<nlohmann::json_schema::json_validator>();
    validator->set_root_schema(schema);
    m_validator = std::move(validator);
    return {};
  }
  catch (const std::exception& ex)
  {
    return ex.what();
  }
}

// Loads the schema: the external file first, the built-in copy when that fails.
bool schema_checker_cai::load_cai(const std::filesystem::path& external_file, load_report& report)
{
  m_ready = false;

  // step 1: external file
  std::string text;
  if (!external_file.empty())
  {
    if (read_file_cai(external_file, text))
    {
      const std::string why = try_load_cai(text);
      if (why.empty())
      {
        m_ready  = true;
        m_source = "loaded file " + mx::util::to_utf8_cai(external_file);
        return true;
      }
      report.add_warning("/", "schema file " + mx::util::to_utf8_cai(external_file) + " was not used: " + why);
    }
    else
    {
      report.add_warning("/", "schema file not found: " + mx::util::to_utf8_cai(external_file));
    }
  }

  // step 2: built-in copy
  const std::string why = try_load_cai(std::string(k_builtin_mission_schema, k_builtin_mission_schema_size));
  if (why.empty())
  {
    m_ready  = true;
    m_source = "using built-in copy";
    return true;
  }

  report.add_error("/", "built-in schema could not be loaded: " + why);
  m_source = "no schema";
  return false;
}

// True when a schema is loaded.
bool schema_checker_cai::is_ready_cai() const
{
  return m_ready;
}

// Text for the log: which schema is in use.
const std::string& schema_checker_cai::source_cai() const
{
  return m_source;
}

// Checks "doc" and adds every problem to "report". Returns true when it passed.
bool schema_checker_cai::validate_cai(const nlohmann::ordered_json& doc, load_report& report) const
{
  if (!m_ready || !m_validator)
  {
    report.add_error("/", "no schema loaded, the mission could not be checked");
    return false;
  }

  try
  {
    // step 1: the validator takes nlohmann::json, so make a short-lived copy
    const nlohmann::json copy = nlohmann::json::parse(doc.dump());

    // step 2: validate and collect every problem
    collect_errors_cai handler;
    m_validator->validate(copy, handler);

    // step 3: clean up the messages and add them to the report
    const auto cleaned = clean_up_cai(handler.errors_cai());
    for (const auto& r : cleaned)
      report.results.push_back(r);
    return cleaned.empty();
  }
  catch (const std::exception& ex)
  {
    report.add_error("/", std::string("schema check failed: ") + ex.what());
    return false;
  }
}

} // namespace mx::mission::io
