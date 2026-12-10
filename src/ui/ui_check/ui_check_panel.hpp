#pragma once
// =====================================================================================
// ui/ui_check/ui_check_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   A developer screen that shows every shared UI part once (fonts, icons, buttons,
//   help markers, pills, status strips, unit fields, popups), so the look and the
//   behaviour can be checked in X-Plane and in the test app before real screens use
//   them. Not shown to users.
//
// Functions:
//   ui_draw_cai() - draws all samples.
// =====================================================================================

#include <optional>
#include <string>

#include "core/settings/settings.hpp"
#include "core/sim/dataref.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

// ui_check_panel_cai
// Role: the UI samples screen (see the file comment).
class ui_check_panel_cai : public panel_cai
{
public:
  // Keeps the settings for the unit system toggle.
  explicit ui_check_panel_cai(mx::settings::settings_data& settings) : m_settings(settings) {}

  const char* id_cai() const override { return "ui_check"; }
  std::string title_cai() const override { return std::string("Mission-X v4: UI check") + (m_dirty ? " *" : ""); }
  ImVec2      default_size_cai() const override { return ImVec2(560.0f, 620.0f); }

  // Draws all samples.
  void ui_draw_cai() override;

  // The datarefs to try in the "Datarefs" part (nullptr = the part is hidden).
  void set_datarefs_cai(mx::sim::dataref_registry_cai* registry) { m_datarefs = registry; }

private:
  mx::settings::settings_data& m_settings;
  bool                         m_dirty{ true };
  std::string                  m_text{ "Z\xC3\xBCrich \xE2\x80\x94 Gen\xC3\xA8ve" };   // Zürich — Genève
  std::optional<double>        m_radius_m{ 40.0 };
  double                       m_elev_ft{ 2686.0 };
  std::optional<double>        m_radius_nm{ 6.0 };
  std::optional<double>        m_hold_sec;
  std::optional<bool>          m_on_ground;
  std::string                  m_last_commit;
  mx::sim::dataref_registry_cai* m_datarefs{ nullptr };
  std::string                  m_dref_name{ "sim/flightmodel/position/indicated_airspeed" };
  std::string                  m_dref_value;
};

} // namespace mx::ui
