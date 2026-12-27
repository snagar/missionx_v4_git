#pragma once
// =====================================================================================
// core/util/status_board.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 80: what the end user's status bar shows. Any thread posts here (the HTTP worker,
//   the database, the mission builder); the window reads a snapshot each frame.
//   - a job: a long piece of work with a name, a stage, the time it has run and a Cancel flag;
//   - info: a short result ("SimBrief: 200 in 840 ms"), shown k_status_info_sec;
//   - warning / error: shown k_status_warn_sec ("overpass-api.de did not answer").
//   The bar shows only the lines there are: 0 to 3. The last k_status_history_size messages
//   are kept for "Last messages".
//   Never post secrets (Designer access codes, keys, tokens) or licensed nav data.
// =====================================================================================

#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mx::util
{

inline constexpr double      k_status_info_sec     = 10.0;   // an info line stays this long
inline constexpr double      k_status_warn_sec     = 25.0;   // a warning or error line stays this long
inline constexpr std::size_t k_status_history_size = 50;

enum class status_kind
{
  info,
  warning,
  error
};

struct status_message
{
  status_kind kind{ status_kind::info };
  std::string text;
  double      at_sec{ 0.0 };   // board time (seconds since the board started)
};

struct status_job_line
{
  std::uint64_t id{ 0 };
  std::string   task;
  std::string   stage;
  double        elapsed_sec{ 0.0 };
  bool          can_cancel{ false };
  bool          cancel_asked{ false };
};

// What to show now: each part only when there is one.
struct status_view
{
  std::optional<status_job_line> job;    // the newest running job
  int                            other_jobs{ 0 };
  std::optional<status_message>  info;   // the newest info still shown
  std::optional<status_message>  warn;   // the newest warning / error still shown
  int                            line_count() const { return (job ? 1 : 0) + (info ? 1 : 0) + (warn ? 1 : 0); }
};

class status_board_cai
{
public:
  // jobs: begin returns its id; stage and end take it. A job with can_cancel shows Cancel.
  std::uint64_t begin_job_cai(std::string task, bool can_cancel = false);
  void          job_stage_cai(std::uint64_t id, std::string stage);
  // ends the job; "result" (when not empty) is posted as info (ok) or a warning
  void          end_job_cai(std::uint64_t id, bool ok, std::string result = {});
  void          cancel_job_cai(std::uint64_t id);         // the window's Cancel
  bool          job_cancelled_cai(std::uint64_t id) const;  // the worker asks

  void post_cai(status_kind kind, std::string text);
  void info_cai(std::string text) { post_cai(status_kind::info, std::move(text)); }
  void warn_cai(std::string text) { post_cai(status_kind::warning, std::move(text)); }

  status_view                 view_cai() const;
  std::vector<status_message> history_cai() const;   // oldest first
  double                      now_sec_cai() const;
  void                        clear_cai();           // tests

private:
  struct job
  {
    std::uint64_t id{ 0 };
    std::string   task;
    std::string   stage;
    double        started_at{ 0.0 };
    bool          can_cancel{ false };
    bool          cancel_asked{ false };
  };

  mutable std::mutex                        m_mutex;
  std::chrono::steady_clock::time_point     m_start{ std::chrono::steady_clock::now() };
  std::uint64_t                             m_next_id{ 1 };
  std::vector<job>                          m_jobs;
  std::deque<status_message>                m_history;
};

// The one board of the plugin / test app.
status_board_cai& status_board_instance_cai();

} // namespace mx::util
