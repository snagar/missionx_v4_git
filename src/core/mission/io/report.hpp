#pragma once
// =====================================================================================
// core/mission/io/report.hpp
// Developer: Snagar.Dev
//
// Role:
//   The result list of loading, checking or saving a mission. Every result has a
//   severity (error or warning), a JSON path (for example "/flight_plan/legs/0") and
//   a text in Simple English.
//
// Functions (load_report):
//   add_error()     - adds an error.
//   add_warning()   - adds a warning.
//   has_errors()    - true when at least one error was added.
//   error_count()   - number of errors.
//   warning_count() - number of warnings.
//
// Flow:
//   load / check / save steps -> add_error() / add_warning() -> caller reads results
//   (user mode: errors stop the mission; Designer: everything goes to the error list).
// =====================================================================================

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mx::mission::io
{

// How serious a result is.
// error: the mission cannot start; warning: it may not work as meant; info: something is
// not filled in yet (FIXES D33) - never blocks, never counts as a warning. The order is
// "worst first" (a smaller value is worse).
enum class severity { error, warning, info };

// check_result
// Role: one error or warning.
struct check_result
{
  severity    level{ severity::error };
  std::string path;   // JSON path, "/" for the whole file
  std::string text;
};

// load_report
// Role: all results of one load, check or save.
struct load_report
{
  std::vector<check_result> results;

  // Adds an error.
  void add_error(std::string path, std::string text)
  {
    results.push_back({ severity::error, std::move(path), std::move(text) });
  }

  // Adds a warning.
  void add_warning(std::string path, std::string text)
  {
    results.push_back({ severity::warning, std::move(path), std::move(text) });
  }

  // True when at least one error was added.
  void add_info(std::string path, std::string text)
  {
    results.push_back({ severity::info, std::move(path), std::move(text) });
  }

  bool has_errors() const
  {
    for (const auto& r : results)
      if (r.level == severity::error)
        return true;
    return false;
  }

  // Number of errors.
  std::size_t error_count() const
  {
    std::size_t n = 0;
    for (const auto& r : results)
      if (r.level == severity::error)
        ++n;
    return n;
  }

  // Number of warnings.
  std::size_t warning_count() const
  {
    std::size_t n = 0;
    for (const auto& r : results)
      if (r.level == severity::warning)
        ++n;
    return n;
  }

  std::size_t info_count() const
  {
    std::size_t n = 0;
    for (const auto& r : results)
      if (r.level == severity::info)
        ++n;
    return n;
  }
};

} // namespace mx::mission::io
