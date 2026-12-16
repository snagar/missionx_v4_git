#pragma once
// =====================================================================================
// ui/designer/start_page.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's start page (build 26): shown in the outline window while no mission is
//   open, so nothing looks editable before the designer chose what to work on.
//
// Layout:
//   a short explanation
//   New mission | Open...                      (the same popups as the toolbar)
//   Recent missions: the last k_start_recent_count files that still exist; title, folder,
//   date; one click opens; the mission open when X-Plane closed is marked "last open".
//
// The recent list is read when the page appears (reading 5 small headers), not each frame.
// =====================================================================================

#include <string>
#include <vector>

#include "core/designer/mission_list.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{

inline constexpr std::size_t k_start_recent_count = 5;

// start_page_cai
// Role: see the file comment.
class start_page_cai
{
public:
  explicit start_page_cai(designer_session_cai& session) : m_session(session) {}

  void ui_draw_cai();

private:
  designer_session_cai&                    m_session;
  std::vector<mx::designer::mission_entry> m_recent;
  std::vector<std::string>                 m_dates;
  int                                      m_seen_frame{ -10 };   // the frame it was last drawn
};

} // namespace mx::ui
