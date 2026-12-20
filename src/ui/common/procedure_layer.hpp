#pragma once
// =====================================================================================
// ui/common/procedure_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 51: procedures on the map. The airport panel lists an airport's approaches,
//   SIDs and STARs ("Procedures" section); a checked one is drawn on the map:
//     - every transition, as a wide see-through band with a thin line in the middle
//       (colours: approach green, missed approach red, SID violet, STAR teal);
//     - open legs (their end depends on the plane) dashed, with an arrow;
//     - fixes (triangles) and navaids (VOR hexagon, NDB circle) with their names, and the
//       altitude / speed limits when zoomed in (labels share the map's label list);
//     - hovering a line shows what it is; a click selects it (the plate comes in build 52).
//   The data source (Custom Data / X-Plane data) is picked on the map's tool row.
//
// Classes:
//   procedure_layer_cai - the shown procedures, their paths, drawing, hit test, UI parts.
// =====================================================================================

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/nav/proc_path.hpp"
#include "core/nav/procedures.hpp"

namespace mx::sim
{
class sim_interface_cai;
}

namespace mx::ui
{

class world_map_view_cai;

inline constexpr float k_proc_band_px        = 9.0f;     // the see-through band
inline constexpr float k_proc_band_alpha     = 0.35f;
inline constexpr float k_proc_line_px        = 2.0f;     // the line in the middle
inline constexpr float k_proc_hover_px       = 7.0f;     // a click / hover this close picks a line
inline constexpr float k_proc_label_ppd      = 250.0f;   // fix names from this zoom
inline constexpr float k_proc_limits_ppd     = 600.0f;   // + altitude / speed limits from this zoom
inline constexpr float k_proc_dash_px        = 8.0f;

class procedure_layer_cai
{
public:
  struct shown
  {
    std::string                                       icao;
    mx::nav::proc_kind                                kind{ mx::nav::proc_kind::approach };
    std::string                                       ident;
    std::shared_ptr<const mx::nav::airport_procedures> ap;
    std::vector<mx::nav::proc_path>                   paths;      // one per transition
    double                                            mag_var{ 0.0 };
  };
  struct hit
  {
    std::size_t shown_index{ 0 };
    std::size_t path_index{ 0 };
    std::size_t segment_index{ 0 };
  };

  // The X-Plane folder and the setting text ("custom" / "xplane"); changes drop what is shown.
  void set_source_cai(const std::filesystem::path& xplane_root, const std::string& source_text);
  void set_sim_cai(const mx::sim::sim_interface_cai* sim) { m_sim = sim; }

  // The tool row button: "Nav: Custom Data 2612 ▾" (true = the source changed; "source_text" is updated).
  bool ui_source_button_cai(std::string& source_text);

  // The airport panel section (lists, checkboxes).
  void ui_airport_section_cai(const std::string& icao, double lat, double lon);

  // Drawn by the map (layers); "hovered" = the mouse is over the map.
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered);
  // A click on the map: true when it hit a procedure line (it becomes the selected one).
  bool click_cai(world_map_view_cai& view, ImVec2 screen);

  [[nodiscard]] const std::vector<shown>& shown_cai() const { return m_shown; }
  [[nodiscard]] const std::optional<hit>& selected_cai() const { return m_selected; }
  [[nodiscard]] bool                      is_shown_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident) const;
  void                                    show_cai(const std::shared_ptr<const mx::nav::airport_procedures>& ap, const mx::nav::procedure& p);
  void                                    hide_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident);
  void                                    hide_all_cai();

  [[nodiscard]] static ImU32       color_cai(mx::nav::proc_kind kind, bool missed, float alpha = 1.0f);
  [[nodiscard]] static std::string kind_text_cai(mx::nav::proc_kind kind);   // "Approach", "SID", "STAR"
  // "I09  ILS RW09  LPV" / "TESTA1  RW09"
  [[nodiscard]] static std::string procedure_text_cai(const mx::nav::procedure& p);

private:
  [[nodiscard]] std::optional<hit> hit_test_cai(const world_map_view_cai& view, ImVec2 screen) const;
  void                             draw_fixes_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const;
  [[nodiscard]] std::string        hit_text_cai(const hit& h) const;

  std::unique_ptr<mx::nav::procedures_service_cai> m_service;
  std::filesystem::path                            m_root;
  std::string                                      m_source_text;
  const mx::sim::sim_interface_cai*                m_sim{ nullptr };
  std::vector<shown>                               m_shown;
  std::optional<hit>                               m_selected;
  std::optional<hit>                               m_hover;
};

} // namespace mx::ui
