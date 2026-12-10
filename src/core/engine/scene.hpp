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
//   update_cai() each frame -> items whose object finished loading get their instance
//   clear_cai() -> every instance destroyed, every object released
//
// Positions:
//   where:   runner.resolve_cai(at, leg)  (own target, point, leg target, task, trigger,
//            plane + offset)
//   height:  a point with elev_ft -> that height above sea level; otherwise the ground
//            under the point + above_ground_ft
//   heading: heading_deg (+ the plane's heading at leg / mission start with
//            "heading_from": "plane_heading"); ring markers face outwards
//
// Files: an object id -> its file: a library path first, then <root>/obj/<file>
//        (CODING_STANDARD 11.3.2); the log says which one was found.
// =====================================================================================

#include <string>
#include <vector>

#include "core/engine/runner.hpp"
#include "core/mission/io/paths.hpp"
#include "core/sim/object_backend.hpp"

namespace mx::engine
{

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

  // Creates instances for objects that finished loading.
  void update_cai();

  // Removes everything.
  void clear_cai();

  // Places every instance again (X-Plane shifted its local coordinates).
  void reposition_all_cai();

  // Markers on / off (the pilot's "hide markers" button).
  void set_markers_visible_cai(bool visible);
  bool markers_visible_cai() const { return m_markers_visible; }

  // For the UI and tests.
  int                             shown_count_cai() const;
  int                             waiting_count_cai() const;
  const std::vector<std::string>& problems_cai() const { return m_problems; }

private:
  struct item
  {
    std::string         leg;        // "" = mission level
    bool                is_marker{ false };
    std::string         file;       // what the backend loads
    mx::sim::world_pose pose;
    int                 instance{ 0 };
    bool                failed{ false };
  };

  void leg_changed_cai(const std::string& leg, bool started);
  void place_leg_items_cai(const std::string& leg_id);
  void remove_leg_items_cai(const std::string& leg_id);
  void add_item_cai(const std::string& leg, bool is_marker, const std::string& object_id, const geo_point& where,
                    std::optional<double> elev_ft, std::optional<double> above_ground_ft, double heading, double pitch, double roll);
  void add_ring_cai(const std::string& leg, const std::string& object_id, const geo_point& center, double radius_m, int count,
                    std::optional<double> above_ground_ft);
  // The object's file, loaded (or loading). "" when the id or the file is missing.
  std::string file_for_cai(const std::string& object_id);
  double      heading_base_cai(const std::string& leg) const;

  mx::sim::object_backend_cai&              m_backend;
  const mx::mission::io::object_finder_cai* m_finder;
  mx::mission::io::mission_folders          m_folders;
  mission_runner_cai&                       m_runner;
  std::vector<item>                         m_items;
  std::vector<std::string>                  m_problems;
  std::map<std::string, std::string>        m_files;   // object id -> file ("" = not found)
  bool                                      m_markers_visible{ true };
};

} // namespace mx::engine
