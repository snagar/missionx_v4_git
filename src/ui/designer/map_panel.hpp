#pragma once
// =====================================================================================
// ui/designer/map_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's Map window (M1a-1, build 32): the shared world map (world_map_view) in
//   its own window, because the Inspector is too narrow for it. On the map: the edited
//   mission as the 2D map cues see it (always on here, whatever the X-Plane map cue
//   setting): the route, task areas, a big star at each leg's mandatory target, small
//   stars at the other tasks, the start as a plane. The selected leg is bright.
//
//   show_leg_cai(): the Map icon of a leg (outline, Inspector) opens the window and
//   centres the map on that leg's target once its shapes are built.
// =====================================================================================

#include <string>

#include "core/map/map_cue_source.hpp"
#include "core/map/world_data.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"
#include "ui/common/airport_layer.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/panel.hpp"
#include "ui/common/world_map_view.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{

inline constexpr float k_map_focus_ppd = 400.0f;   // the zoom a leg's Map icon uses (about 2 km across 760 px)

class map_panel_cai : public panel_cai
{
public:
  map_panel_cai(mx::map::world_data_loader_cai& loader, designer_session_cai* session, const mx::sim::sim_interface_cai* sim)
    : m_view(loader), m_session(session), m_sim(sim), m_cues(m_cue_settings)
  {
    m_view.ui_extra_tools = [this] { ui_plane_tools_cai(); };   // build 36: plane / follow toggles (build 37: markers, labels)
    m_view.copy_text      = [](const std::string& text) { return copy_cai(text); };   // build 37: long press
    m_view.on_user_moved  = [this] {   // build 39
      if (m_session != nullptr)
        m_session->settings_cai().map_follow_plane = false;
    };
    m_view.draw_layers    = [this](ImDrawList* dl, bool hovered) { draw_airports_cai(dl, hovered); };   // build 38: airports
  }

  const char* id_cai() const override { return designer_session_cai::k_map_id; }
  std::string title_cai() const override { return "Map"; }
  ImVec2      default_size_cai() const override { return ImVec2(760.0f, 480.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(320.0f, 240.0f); }
  void        ui_draw_cai() override;

  // Centre on this leg's target (selects the leg too).
  void show_leg_cai(const std::string& leg_id);

  world_map_view_cai& view_cai() { return m_view; }

private:
  void update_overlay_cai();
  void update_plane_cai();
  void ui_plane_tools_cai();
  void draw_airports_cai(ImDrawList* dl, bool hovered);
  void ui_airport_search_cai();
  void go_to_airport_cai(const mx::db::airport_row& row);

  world_map_view_cai                m_view;
  designer_session_cai*             m_session{ nullptr };
  const mx::sim::sim_interface_cai* m_sim{ nullptr };
  mx::settings::settings_data       m_cue_settings;   // own copy: cues always on in this window
  mx::map::map_cue_source_cai       m_cues;
  std::string                       m_focus_leg;      // waiting to centre on it
  double                            m_clock{ 0.0 };
  airport_layer_cai                 m_airports;         // build 38 (M1b)
  std::string                       m_search;           // the search box
  std::string                       m_searched;         // the text the results are for
  std::vector<mx::db::airport_row>  m_found;
  bool                              m_show_found{ false };
};

} // namespace mx::ui
