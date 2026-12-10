#pragma once
// =====================================================================================
// tools/test_app/fake_sim_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   Test app only: a window that edits the fake sim's plane and camera, so the Designer's
//   capture buttons and "add at the plane" can be tried without X-Plane.
//
// Functions:
//   ui_draw_cai() - number fields for the plane and the camera; "Camera = plane".
// =====================================================================================

#include <imgui.h>

#include "core/sim/fake/fake_sim.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

// fake_sim_panel_cai
// Role: edits a fake_sim_cai (see the file comment).
class fake_sim_panel_cai : public panel_cai
{
public:
  explicit fake_sim_panel_cai(mx::sim::fake_sim_cai& sim) : m_sim(sim) {}

  const char* id_cai() const override { return "fake_sim"; }
  std::string title_cai() const override { return "Fake sim (test app)"; }
  ImVec2      default_size_cai() const override { return ImVec2(320.0f, 330.0f); }

  void ui_draw_cai() override
  {
    auto& p = m_sim.m_plane;
    ImGui::SeparatorText("Plane");
    ImGui::InputDouble("lat##p", &p.lat, 0.0001, 0.01, "%.6f");
    ImGui::InputDouble("lon##p", &p.lon, 0.0001, 0.01, "%.6f");
    ImGui::InputDouble("AGL m##p", &p.agl_m, 1.0, 10.0, "%.1f");
    ImGui::InputDouble("heading##p", &p.heading_deg, 1.0, 10.0, "%.0f");
    ImGui::Checkbox("on the ground", &p.on_ground);

    auto& c = m_sim.m_camera;
    ImGui::SeparatorText("Camera");
    ImGui::InputDouble("lat##c", &c.lat, 0.0001, 0.01, "%.6f");
    ImGui::InputDouble("lon##c", &c.lon, 0.0001, 0.01, "%.6f");
    ImGui::InputDouble("AGL m##c", &c.agl_m, 1.0, 10.0, "%.1f");
    ImGui::InputDouble("heading##c", &c.heading_deg, 1.0, 10.0, "%.0f");
    if (ImGui::Button("Camera = plane"))
    {
      c.lat         = p.lat;
      c.lon         = p.lon;
      c.agl_m       = p.agl_m + 2.0;
      c.heading_deg = p.heading_deg;
    }
    ImGui::SeparatorText("Plane size");
    ImGui::InputDouble("wing span m", &m_sim.m_wing_span_m, 0.5, 5.0, "%.1f");
  }

private:
  mx::sim::fake_sim_cai& m_sim;
};

} // namespace mx::ui
