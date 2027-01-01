// =====================================================================================
// core/util/status_board.cpp
// Developer: Snagar.Dev
// build 80: see status_board.hpp.
// =====================================================================================

#include "core/util/status_board.hpp"

#include <algorithm>

namespace mx::util
{

status_board_cai& status_board_instance_cai()
{
  static status_board_cai board;
  return board;
}

double status_board_cai::now_sec_cai() const
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
}

std::uint64_t status_board_cai::begin_job_cai(std::string task, bool can_cancel)
{
  const double      now = now_sec_cai();
  std::scoped_lock  lock(m_mutex);
  job               entry;
  entry.id         = m_next_id++;
  entry.task       = std::move(task);
  entry.started_at = now;
  entry.can_cancel = can_cancel;
  m_jobs.push_back(std::move(entry));
  return m_jobs.back().id;
}

void status_board_cai::job_stage_cai(std::uint64_t id, std::string stage)
{
  std::scoped_lock lock(m_mutex);
  for (auto& entry : m_jobs)
    if (entry.id == id)
      entry.stage = std::move(stage);
}

void status_board_cai::end_job_cai(std::uint64_t id, bool ok, std::string result)
{
  {
    std::scoped_lock lock(m_mutex);
    std::erase_if(m_jobs, [id](const job& entry) { return entry.id == id; });
  }
  if (!result.empty())
    post_cai(ok ? status_kind::info : status_kind::warning, std::move(result));
}

void status_board_cai::cancel_job_cai(std::uint64_t id)
{
  std::scoped_lock lock(m_mutex);
  for (auto& entry : m_jobs)
    if (entry.id == id)
      entry.cancel_asked = true;
}

bool status_board_cai::job_cancelled_cai(std::uint64_t id) const
{
  std::scoped_lock lock(m_mutex);
  for (const auto& entry : m_jobs)
    if (entry.id == id)
      return entry.cancel_asked;
  return false;
}

void status_board_cai::post_cai(status_kind kind, std::string text)
{
  const double     now = now_sec_cai();
  std::scoped_lock lock(m_mutex);
  m_history.push_back(status_message{ kind, std::move(text), now });
  while (m_history.size() > k_status_history_size)
    m_history.pop_front();
}

status_view status_board_cai::view_cai() const
{
  const double     now = now_sec_cai();
  std::scoped_lock lock(m_mutex);
  status_view      view;
  if (!m_jobs.empty())
  {
    const auto& newest = m_jobs.back();
    view.job           = status_job_line{ newest.id, newest.task, newest.stage, now - newest.started_at, newest.can_cancel, newest.cancel_asked };
    view.other_jobs    = static_cast<int>(m_jobs.size()) - 1;
  }
  // 111 fix1: a success clears the warnings and errors before it: walking from the newest, a
  // warning counts only until the first info (the history keeps every line)
  bool seen_info = false;
  for (auto entry = m_history.rbegin(); entry != m_history.rend(); ++entry)
  {
    const double age = now - entry->at_sec;
    if (entry->kind == status_kind::info)
    {
      seen_info = true;
      if (!view.info && age <= k_status_info_sec)
        view.info = *entry;
    }
    else if (!view.warn && !seen_info && age <= k_status_warn_sec)
      view.warn = *entry;
    if (view.info && (view.warn || seen_info))
      break;
  }
  return view;
}

std::vector<status_message> status_board_cai::history_cai() const
{
  std::scoped_lock lock(m_mutex);
  return { m_history.begin(), m_history.end() };
}

void status_board_cai::clear_cai()
{
  std::scoped_lock lock(m_mutex);
  m_jobs.clear();
  m_history.clear();
}

} // namespace mx::util
