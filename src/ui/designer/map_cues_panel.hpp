#pragma once
// =====================================================================================
// ui/designer/map_cues_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   "Map cues" window of the test app (step 15): draws the same 2D map cue shapes the
//   plugin draws on X-Plane's map, on a plain dark canvas, so they can be checked without
//   X-Plane. North is up; the view fits all shapes (and the plane); a mark shows the plane.
//
// Top row:
//   the context ("Designer" / "flight"), "on" for it (the same setting the command
//   missionx_v4/toggle_map_cues flips in X-Plane), and the shape count.
// =====================================================================================

#include "core/map/map_cue_source.hpp"
#include "core/sim/sim_interface.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

// map_cues_panel_cai
// Role: see the file comment.
class map_cues_panel_cai : public panel_cai
{
public:
  map_cues_panel_cai(mx::map::map_cue_source_cai& source, mx::settings::settings_data& settings, const mx::sim::sim_interface_cai& sim)
    : m_source(source), m_settings(settings), m_sim(sim)
  {
  }

  const char* id_cai() const override { return "map_cues"; }
  std::string title_cai() const override { return "Map cues (test)"; }
  ImVec2      default_size_cai() const override { return ImVec2(520.0f, 520.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(300.0f, 300.0f); }

  void ui_draw_cai() override;

private:
  mx::map::map_cue_source_cai&      m_source;
  mx::settings::settings_data&      m_settings;
  const mx::sim::sim_interface_cai& m_sim;
};

} // namespace mx::ui
