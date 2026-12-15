#pragma once
// =====================================================================================
// core/map/map_cue_source.hpp
// Developer: Snagar.Dev
//
// Role:
//   Decides whether the 2D map cues show now, in which mode, and keeps the shapes up to
//   date (step 15). Shared by the plugin's map layer and the test app's window.
//
// The rule:
//   Designer context (the Designer is shown, or a Test fly runs) and the Designer feature:
//     on/off = settings.map_cues_designer (default on). The shapes: the flight's runner
//     during a Test fly, else a preview of the mission being edited ({plane:true}
//     positions at the plane now). Everything is drawn; the selected leg is bright.
//   Otherwise, a mission is flying and the Pro feature "map_cues" is active:
//     on/off = settings.map_cues_flight (default off: opt-in). The active leg only.
//   Anything else: nothing.
//
// Functions:
//   update_cai()  - call often (each frame is fine); rebuilds at most every k_rebuild_sec.
//   shapes_cai()  - the shapes (empty when off).
//   toggle_cai()  - flips the setting of the current context; returns the new state and
//                   the context's name for a message ("Designer" / "flight").
// =====================================================================================

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/activation/features.hpp"
#include "core/engine/runner.hpp"
#include "core/map/map_cues.hpp"
#include "core/settings/settings.hpp"

namespace mx::map
{

// How often the shapes are rebuilt (seconds): positions and task states change slowly.
inline constexpr double k_rebuild_sec = 0.5;

// What the caller knows this frame.
struct cue_inputs
{
  double                               now_sec{ 0.0 };           // any clock in seconds
  bool                                 designer_shown{ false };  // the Designer windows are shown
  const mx::mission::mission*          edited{ nullptr };        // the mission in the Designer
  std::string                          selected_leg;             // the Designer's selected leg ("" = none)
  const mx::engine::mission_runner_cai* flight{ nullptr };       // the flying mission, or nullptr
  bool                                 flight_is_test{ false };  // it came from Test fly
  const mx::sim::sim_interface_cai*    sim{ nullptr };           // for the Designer preview
};

// map_cue_source_cai
// Role: see the file comment.
class map_cue_source_cai
{
public:
  explicit map_cue_source_cai(mx::settings::settings_data& settings) : m_settings(settings) {}

  void update_cai(const cue_inputs& in)
  {
    // step 1: the context and whether the cues are on
    m_designer_context = (in.designer_shown || (in.flight != nullptr && in.flight_is_test))
                         && mx::activation::has_feature_cai(mx::activation::feature::designer);
    bool on = false;
    if (m_designer_context)
      on = m_settings.map_cues_designer;
    else
      on = in.flight != nullptr && mx::activation::has_feature_cai(mx::activation::feature::map_cues) && m_settings.map_cues_flight;
    if (!on)
    {
      m_shapes.clear();
      m_preview.reset();
      m_last_sec = -1.0e9;
      return;
    }

    // step 2: rebuild now and then
    if (in.now_sec - m_last_sec < k_rebuild_sec && in.selected_leg == m_selected_leg && !m_dirty)
      return;
    m_last_sec     = in.now_sec;
    m_selected_leg = in.selected_leg;
    m_dirty        = false;

    cue_options options;
    options.mode         = m_designer_context ? cue_mode::designer : cue_mode::pilot;
    options.selected_leg = in.selected_leg;
    options.show         = m_designer_context ? m_settings.map_cue_designer : m_settings.map_cue_pilot;
    if (in.sim != nullptr && in.sim->is_ready_cai())
    {
      const auto p  = in.sim->plane_cai();
      options.plane = geo_point{ p.lat, p.lon };
    }
    if (in.flight != nullptr)
    {
      m_preview.reset();
      m_shapes = build_cues_cai(*in.flight, options);
      return;
    }
    if (in.edited == nullptr || in.sim == nullptr)
    {
      m_shapes.clear();
      return;
    }
    m_preview = std::make_unique<mx::engine::mission_runner_cai>(*in.edited, *in.sim);
    if (in.sim->is_ready_cai())
    {
      const auto p = in.sim->plane_cai();
      m_preview->set_preview_plane_cai({ p.lat, p.lon }, p.heading_deg);
    }
    m_shapes = build_cues_cai(*m_preview, options);
  }

  const std::vector<cue_shape>& shapes_cai() const { return m_shapes; }

  // The line width of the current context (pixels / map UI units, FIXES M3).
  float line_px_cai() const
  {
    const auto& show = m_designer_context ? m_settings.map_cue_designer : m_settings.map_cue_pilot;
    return static_cast<float>(show.line_px);
  }
  bool                          designer_context_cai() const { return m_designer_context; }

  // Flips the current context's setting. Returns { on, "Designer" or "flight" }.
  std::pair<bool, const char*> toggle_cai()
  {
    m_dirty = true;
    if (m_designer_context)
    {
      m_settings.map_cues_designer = !m_settings.map_cues_designer;
      return { m_settings.map_cues_designer, "Designer" };
    }
    m_settings.map_cues_flight = !m_settings.map_cues_flight;
    return { m_settings.map_cues_flight, "flight" };
  }

private:
  mx::settings::settings_data&                    m_settings;
  bool                                            m_designer_context{ false };
  bool                                            m_dirty{ true };
  double                                          m_last_sec{ -1.0e9 };
  std::string                                     m_selected_leg;
  std::unique_ptr<mx::engine::mission_runner_cai> m_preview;
  std::vector<cue_shape>                          m_shapes;
};

} // namespace mx::map
