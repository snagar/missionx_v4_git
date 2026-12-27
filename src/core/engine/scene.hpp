#pragma once
// =====================================================================================
// core/engine/scene.hpp
// Developer: Snagar.Dev
//
// Role:
//   Shows a mission's 3D objects while it is flown: instances and markers of the active
//   leg, the land_hover markers (ring + center), and the mission-level instances.
//
// Flow:
//   flight_session starts the runner -> place_mission_items_cai()
//   runner.on_leg_change(leg, started) -> place / remove that leg's items
//   update_cai() each frame:
//     - every k_scene_range_check_sec: which items are within their show distance (an
//       instance's show_distance_m, else its object's, else 10 nm; FIXES E1). Items out
//       of range (+5%) lose their instance; nothing is probed or created for them.
//     - at most k_scene_batch_size items per frame are created or refreshed (no stutter):
//       first the visible ones queued by refresh_visible_cai(), then new ones in range.
//   refresh_visible_cai() (XPLM_MSG_SCENERY_LOADED) -> the visible items are queued: their
//       ground is probed again, their height worked out again, the instance moved.
//   clear_cai() -> every instance destroyed, every object released
//
// Positions:
//   where:   runner.resolve_cai(at, leg)  (own target, point, leg target, task, trigger,
//            plane + offset)
//   height:  a point with elev_ft -> that height above sea level; otherwise the ground
//            under the point (probed each time the item is shown or refreshed) +
//            above_ground_ft. While the probe misses, the item waits; after
//            k_ground_wait_sec in range a problem says so.
//   heading: heading_deg (+ the plane's heading at leg / mission start with
//            "heading_from": "plane_heading"); ring markers face outwards
//
// Files: an object id -> its file: a library path first, then <root>/obj/<file>
//        (CODING_STANDARD 11.3.2); the log says which one was found.
// =====================================================================================

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/engine/runner.hpp"
#include "core/mission/defaults.hpp"
#include "core/mission/io/paths.hpp"
#include "core/sim/object_backend.hpp"

namespace mx::engine
{

// How often the scene checks which items are in range (seconds of sim time).
inline constexpr double k_scene_range_check_sec = 0.5;
// The most items created or refreshed in one frame.
inline constexpr int k_scene_batch_size = 30;
// A shown item is removed only past its show distance plus this share (no flicker).
inline constexpr double k_scene_hide_margin = 0.05;
// How long an item in range waits for the ground before a problem is reported.
inline constexpr double k_ground_wait_sec = 20.0;

// scene_cai
// Role: the mission's 3D objects (see the file comment).
class scene_cai
{
public:
  scene_cai(mx::sim::object_backend_cai& backend, const mx::mission::io::object_finder_cai* finder,
            mx::mission::io::mission_folders folders, mission_runner_cai& runner);
  ~scene_cai();
  scene_cai(const scene_cai&)            = delete;
  scene_cai& operator=(const scene_cai&) = delete;

  // Hooks into the runner (leg start / end). Call before runner.start_cai().
  void attach_cai();

  // The mission-level instances (after runner.start_cai()).
  void place_mission_items_cai();
  // build 89: after a checkpoint: the kept items of the legs already done (the active leg's come
  // from the runner's leg start)
  void place_done_legs_cai();

  // Each frame: range checks, then up to k_scene_batch_size creates / refreshes.
  void update_cai();

  // Removes everything.
  void clear_cai();

  // X-Plane loaded new scenery (its local coordinates moved): every visible item is
  // queued to probe its ground again and move (k_scene_batch_size per frame).
  void refresh_visible_cai();
  void reposition_all_cai() { refresh_visible_cai(); }   // the old name

  // Markers on / off (the pilot's "hide markers" button).
  void set_markers_visible_cai(bool visible);
  bool markers_visible_cai() const { return m_markers_visible; }
  // build 98: target markers without a designer's distance are shown within this (the setting)
  void   set_marker_show_distance_cai(double metres);
  double marker_show_distance_cai() const { return m_marker_show_m; }

  // For the UI and tests.
  int                             shown_count_cai() const;
  int                             waiting_count_cai() const;   // in range, loading
  int                             far_count_cai() const;       // out of range (not shown)
  int                             ground_wait_count_cai() const;   // in range, waiting for the ground
  const std::vector<std::string>& problems_cai() const { return m_problems; }

private:
  struct item
  {
    std::string           leg;        // "" = mission level
    bool                  is_marker{ false };
    bool                  leg_only{ false };   // build 89: removed when its leg ends (else: kept until the mission ends)
    std::string           name;       // for problems: the object id
    std::string           file;       // what the backend loads
    mx::sim::world_pose   pose;
    std::optional<double> above_ground_m;   // set = the height comes from the ground probe
    double                show_m{ 0.0 };    // shown within this distance
    bool                  own_show{ false };   // build 98: the designer set it (the instance's or the object's)
    int                   instance{ 0 };
    bool                  failed{ false };
    bool                  in_range{ false };
    bool                  refresh{ false };          // visible: probe again and move (scenery load)
    double                ground_wait_since{ -1.0 };  // sim time of the first missed probe (-1 = none)
    bool                  ground_warned{ false };
  };

  void leg_changed_cai(const std::string& leg, bool started);
  void place_leg_items_cai(const std::string& leg_id);
  // build 89: leg_only = only the items that go with their leg (the leg ended); else all of them
  void remove_leg_items_cai(const std::string& leg_id, bool leg_only = false);
  void add_item_cai(const std::string& leg, bool is_marker, const std::string& object_id, const geo_point& where,
                    std::optional<double> elev_ft, std::optional<double> above_ground_ft, double heading, double pitch, double roll,
                    std::optional<double> show_distance_m = std::nullopt, bool leg_only = false);
  void add_ring_cai(const std::string& leg, const std::string& object_id, const geo_point& center, double radius_m, int count,
                    std::optional<double> above_ground_ft, bool leg_only = true);
  // The show distance: the instance's, else the object's, else the default.
  // build 98: a marker without one: the pilot's setting. own: set when the designer gave one.
  double show_distance_cai(const std::string& object_id, std::optional<double> own_m, bool is_marker = false, bool* own = nullptr) const;
  void   check_ranges_cai();
  // The ground height for an item that needs it; false (and the wait noted) on a miss.
  bool   probe_ground_cai(item& it);
  void   hide_item_cai(item& it);
  bool   hidden_marker_cai(const item& it) const { return it.is_marker && !m_markers_visible; }
  // The object's file, loaded (or loading). "" when the id or the file is missing.
  std::string file_for_cai(const std::string& object_id);
  double      heading_base_cai(const std::string& leg) const;

  mx::sim::object_backend_cai&              m_backend;
  const mx::mission::io::object_finder_cai* m_finder;
  double                                    m_marker_show_m{ mx::mission::k_default_marker_show_distance_m };   // build 98
  mx::mission::io::mission_folders          m_folders;
  mission_runner_cai&                       m_runner;
  std::vector<item>                         m_items;
  std::vector<std::string>                  m_problems;
  std::map<std::string, std::string>        m_files;   // object id -> file ("" = not found)
  bool                                      m_markers_visible{ true };
  double                                    m_last_range_check{ -1.0e9 };
};

} // namespace mx::engine
