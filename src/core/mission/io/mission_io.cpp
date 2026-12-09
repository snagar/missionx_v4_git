// =====================================================================================
// core/mission/io/mission_io.cpp
// Developer: Snagar.Dev
//
// Role:
//   Loads and saves mission files (see mission_io.hpp).
// =====================================================================================

#include "core/mission/io/mission_io.hpp"

#include <fstream>
#include <set>
#include <sstream>
#include <vector>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "core/mission/io/json_read.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::mission::io
{
namespace
{

// Removes nlohmann's "[json.exception.parse_error.101] " prefix from a message.
std::string clean_parse_message_cai(const std::string& what)
{
  const auto end = what.find("] ");
  return end == std::string::npos ? what : what.substr(end + 2);
}

// True when "path" is "base" or below it ("/a/b" is below "/a").
bool is_same_or_below_cai(const std::string& path, const std::string& base)
{
  if (base == "/")
    return false;  // a root-level problem does not hide everything below it
  return path == base || (path.rfind(base, 0) == 0 && path.size() > base.size() && path[base.size()] == '/');
}

// Removes a UTF-8 BOM, which some editors on Windows add.
void strip_bom_cai(std::string& text)
{
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB
      && static_cast<unsigned char>(text[2]) == 0xBF)
    text.erase(0, 3);
}

// dup_key_finder_cai
// Role: watches the parser and reports keys that appear twice in the same object.
//       JSON keeps only the last one, so the first would be lost without a word.
//       A duplicate "//" key is a warning (a comment is lost); any other is an error.
// Functions:
//   on_event_cai() - called by the parser for every event.
// Flow:
//   ordered_json::parse(callback) -> on_event_cai() -> report
class dup_key_finder_cai
{
public:
  // Keeps the report to write into.
  explicit dup_key_finder_cai(load_report& report) : m_report(report) {}

  // Called by the parser for every event. Always returns true (keep everything).
  bool on_event_cai(nlohmann::ordered_json::parse_event_t event, const nlohmann::ordered_json& parsed)
  {
    using ev = nlohmann::ordered_json::parse_event_t;
    switch (event)
    {
      case ev::object_start:
      case ev::array_start:
        m_frames.push_back({ event == ev::array_start, {}, child_path_cai(), 0, {} });
        break;

      case ev::key:
      {
        auto& top       = m_frames.back();
        top.pending_key = parsed.get<std::string>();
        if (!top.keys.insert(top.pending_key).second)
        {
          const std::string path = top.path + "/" + top.pending_key;
          if (top.pending_key.rfind("//", 0) == 0)
            m_report.add_warning(path, "comment key '" + top.pending_key + "' appears twice; only the last one is kept (use \"//2\", \"//note\", ...)");
          else
            m_report.add_error(path, "key '" + top.pending_key + "' appears twice in the same object; only the last one is kept");
        }
        break;
      }

      case ev::object_end:
      case ev::array_end:
        m_frames.pop_back();
        count_element_cai();
        break;

      case ev::value:
        count_element_cai();
        break;
    }
    return true;
  }

private:
  // frame
  // Role: one open object or array while parsing.
  struct frame
  {
    bool                  is_array{ false };
    std::set<std::string> keys;
    std::string           path;
    std::size_t           index{ 0 };
    std::string           pending_key;
  };

  // Path of the next child of the current frame.
  std::string child_path_cai() const
  {
    if (m_frames.empty())
      return {};
    const auto& top = m_frames.back();
    return top.is_array ? top.path + "/" + std::to_string(top.index) : top.path + "/" + top.pending_key;
  }

  // Counts a finished element when the current frame is an array.
  void count_element_cai()
  {
    if (!m_frames.empty() && m_frames.back().is_array)
      ++m_frames.back().index;
  }

  load_report&       m_report;
  std::vector<frame> m_frames;
};

} // namespace


// Loads a mission file. See mission_io.hpp.
load_result load_mission_cai(const std::filesystem::path& file,
                             const schema_checker_cai& checker,
                             const object_finder_cai*  finder)
{
  load_result out;

  try
  {
    // step 1: read the file
    std::ifstream in(file, std::ios::binary);
    if (!in)
    {
      out.report.add_error("/", "cannot open file: " + mx::util::to_utf8_cai(file));
      return out;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    strip_bom_cai(text);

    // step 2: parse. Comments are allowed; they are not kept (use "//" keys for that).
    nlohmann::ordered_json root;
    try
    {
      dup_key_finder_cai finder_dups(out.report);
      root = nlohmann::ordered_json::parse(
        text,
        [&finder_dups](int /*depth*/, nlohmann::ordered_json::parse_event_t event, nlohmann::ordered_json& parsed) {
          return finder_dups.on_event_cai(event, parsed);
        },
        true,
        true);
    }
    catch (const nlohmann::json::parse_error& ex)
    {
      out.report.add_error("/", "not valid JSON: " + clean_parse_message_cai(ex.what()));
      return out;
    }
    out.parsed = true;

    // step 3: schema check (all problems are collected)
    const bool schema_ok = checker.validate_cai(root, out.report);

    // step 4: read the structs, even when the schema check failed
    load_report read_report;
    read_mission_cai(root, out.data, read_report);

    // step 5: keep reader problems only where the schema check did not already report
    //         the same place (so one mistake is not listed twice)
    for (auto& r : read_report.results)
    {
      bool already = false;
      for (const auto& s : out.report.results)
        if (is_same_or_below_cai(r.path, s.path) || is_same_or_below_cai(s.path, r.path))
          already = true;
      if (!already)
        out.report.results.push_back(std::move(r));
    }

    // step 6: checks 3-7, only when the schema check passed
    if (schema_ok && !out.report.has_errors())
    {
      check_options options;
      options.folders = folders_for_file_cai(file);
      options.finder  = finder;
      run_checks_cai(out.data, options, out.report);
    }
  }
  catch (const std::exception& ex)
  {
    out.report.add_error("/", std::string("unexpected problem while loading: ") + ex.what());
  }
  return out;
}

// Saves a mission file. See mission_io.hpp.
load_report save_mission_cai(const mission& m, const std::filesystem::path& file)
{
  load_report report;

  try
  {
    // step 1: build the text. UTF-8 is written as is (not as \u escapes).
    const std::string text =
      write_mission_cai(m).dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";

    // step 2: write a temp file next to the target
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
      std::ofstream outf(tmp, std::ios::binary | std::ios::trunc);
      if (!outf)
      {
        report.add_error("/", "cannot write file: " + mx::util::to_utf8_cai(tmp));
        return report;
      }
      outf << text;
      if (!outf)
      {
        report.add_error("/", "write failed: " + mx::util::to_utf8_cai(tmp));
        return report;
      }
    }

    // step 3: replace the target with the temp file
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec)
    {
      // Windows cannot rename over an existing file in some cases: remove, then rename.
      std::filesystem::remove(file, ec);
      std::filesystem::rename(tmp, file, ec);
      if (ec)
        report.add_error("/", "cannot replace file " + mx::util::to_utf8_cai(file) + ": " + ec.message());
    }
  }
  catch (const std::exception& ex)
  {
    report.add_error("/", std::string("unexpected problem while saving: ") + ex.what());
  }
  return report;
}

} // namespace mx::mission::io
