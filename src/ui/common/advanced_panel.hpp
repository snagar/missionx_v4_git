// =====================================================================================
// src/ui/common/advanced_panel.hpp
// Developer: Snagar.Dev
//
// Role: build 110: the Advanced settings' three tabs (Date and time, Weight, Weather), shared
//       by the Flight plan page (in its window) and the Generate screen (its step 3).
//
//   advanced_panel_state   - what the tabs keep between frames (the typed weights, a tab to show).
//   ui_advanced_tabs_cai() - draws the tabs; true when an option changed. "plan" = the flight
//                            plan (its departure and SimBrief weights); nullptr = Generate (those
//                            choices are greyed out, with a note why).
// =====================================================================================

#pragma once

#include <string>

#include "core/flightplan/plan_advanced.hpp"

namespace mx::ui
{

struct advanced_panel_state
{
  std::string crew_kg_text;
  std::string payload_text;
  std::string fuel_text;
  int         tab_pick{ -1 };   // a tab to show once (0 time, 1 weight, 2 weather), -1 = as it is

  void clear_texts_cai()
  {
    crew_kg_text.clear();
    payload_text.clear();
    fuel_text.clear();
  }
};

bool ui_advanced_tabs_cai(const char* id, flightplan::advanced_options& options, const flightplan::flight_plan* plan, advanced_panel_state& state);

} // namespace mx::ui
