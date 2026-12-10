// =====================================================================================
// core/engine/scene.cpp
// Developer: Snagar.Dev
//
// Role:
//   The mission's 3D objects (see scene.hpp).
// =====================================================================================

#include "core/engine/scene.hpp"

#include <algorithm>
#include <cmath>
#include <variant>

#include "core/log/log.hpp"
#include "core/mission/defaults.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::engine
{
namespace
{
namespace mm = mx::mission;
} // namespace

scene_cai::scene_cai(mx::sim::object_backend_cai& backend, const mx::mission::io::object_finder_cai* finder,
                     mx::mission::io::mission_folders folders, mission_runner_cai& runner)
  : m_backend(backend), m_finder(finder), m_folders(std::move(folders)), m_runner(runner)
{
}

scene_cai::~scene_cai()
{
  clear_cai();
}

void scene_cai::attach_cai()
{
  auto previous         = m_runner.on_leg_change;
  m_runner.on_leg_change = [this, previous](const std::string& leg, bool started) {
    if (previous)
      previous(leg, started);
    leg_changed_cai(leg, started);
  };
}

void scene_cai::leg_changed_cai(const std::string& leg, bool started)
{
  if (started)
    place_leg_items_cai(leg);
  else
    remove_leg_items_cai(leg);
}

// ---- files -----------------------------------------------------------------------------

std::string scene_cai::file_for_cai(const std::string& object_id)
{
  if (const auto it = m_files.find(object_id); it != m_files.end())
    return it->second;

  std::string out;
  const auto& objects = m_runner.mission_cai().objects;
  const auto  obj     = std::find_if(objects.begin(), objects.end(), [&](const mm::object_file& o) { return o.id == object_id; });
  if (obj == objects.end())
    m_problems.push_back("unknown 3D object id '" + object_id + "'");
  else
  {
    mm::io::load_report report;
    const auto found = mm::io::resolve_file_cai(m_folders, mm::io::file_kind::object, obj->file, m_finder, "/objects/" + object_id, report);
    if (found.how == mm::io::found_as::virtual_path)
    {
      out = obj->file;
      LOG_INFO("found virtual file: {}", out);
      m_backend.load_cai(out, true);
    }
    else if (found.how == mm::io::found_as::physical_path)
    {
      out = mx::util::to_utf8_cai(found.file);
      LOG_INFO("found physical file: {}", out);
      m_backend.load_cai(out, false);
    }
    else
      m_problems.push_back("3D object file not found: " + obj->file);
  }
  m_files[object_id] = out;
  return out;
}

double scene_cai::heading_base_cai(const std::string& leg) const
{
  for (const auto& ls : m_runner.legs_cai())
    if (ls.id == leg)
      return ls.plane_heading_at_start;
  return m_runner.plane_heading_at_start_cai();
}

// ---- items -----------------------------------------------------------------------------

void scene_cai::add_item_cai(const std::string& leg, bool is_marker, const std::string& object_id, const geo_point& where,
                             std::optional<double> elev_ft, std::optional<double> above_ground_ft, double heading, double pitch, double roll)
{
  item it;
  it.leg       = leg;
  it.is_marker = is_marker;
  it.file      = file_for_cai(object_id);
  it.failed    = it.file.empty();
  it.pose      = { where.lat, where.lon, 0.0, std::fmod(heading + 360.0, 360.0), pitch, roll };
  if (elev_ft)
    it.pose.elev_m = *elev_ft * k_m_per_ft;
  else
  {
    const auto ground = m_backend.ground_elev_m_cai(where.lat, where.lon);
    if (!ground)
      m_problems.push_back("no ground height under " + object_id + " (the scenery is not loaded there yet?)");
    it.pose.elev_m = ground.value_or(0.0) + above_ground_ft.value_or(0.0) * k_m_per_ft;
  }
  m_items.push_back(it);
}

void scene_cai::add_ring_cai(const std::string& leg, const std::string& object_id, const geo_point& center, double radius_m, int count,
                             std::optional<double> above_ground_ft)
{
  count = std::clamp(count, mm::k_marker_ring_count_low, mm::k_marker_ring_count_high);
  for (int i = 0; i < count; ++i)
  {
    const double bearing = 360.0 * i / count;
    add_item_cai(leg, true, object_id, destination_cai(center, bearing, radius_m), std::nullopt, above_ground_ft, bearing, 0.0, 0.0);
  }
}

void scene_cai::place_mission_items_cai()
{
  for (const auto& in : m_runner.mission_cai().instances)
  {
    const auto at = m_runner.resolve_cai(in.at, "");
    if (!at)
    {
      m_problems.push_back("instance " + in.id + ": position not found");
      continue;
    }
    const double heading = in.heading_deg.value_or(0.0)
                         + (in.heading_from.value_or(mm::bearing_ref::north) == mm::bearing_ref::plane_heading ? heading_base_cai("") : 0.0);
    add_item_cai("", false, in.object, *at, in.at.at ? in.at.at->elev_ft : std::nullopt, in.above_ground_ft, heading, in.pitch_deg.value_or(0.0),
                 in.roll_deg.value_or(0.0));
  }
  update_cai();
}

void scene_cai::place_leg_items_cai(const std::string& leg_id)
{
  remove_leg_items_cai(leg_id);   // a leg started again
  const auto& legs = m_runner.mission_cai().flight_plan.legs;
  const auto  l    = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& x) { return x.id == leg_id; });
  if (l == legs.end())
    return;

  // step 1: instances
  for (const auto& in : l->instances)
  {
    const auto at = m_runner.resolve_cai(in.at, leg_id);
    if (!at)
    {
      m_problems.push_back("instance " + in.id + ": position not found");
      continue;
    }
    const double heading = in.heading_deg.value_or(0.0)
                         + (in.heading_from.value_or(mm::bearing_ref::north) == mm::bearing_ref::plane_heading ? heading_base_cai(leg_id) : 0.0);
    add_item_cai(leg_id, false, in.object, *at, in.at.at ? in.at.at->elev_ft : std::nullopt, in.above_ground_ft, heading,
                 in.pitch_deg.value_or(0.0), in.roll_deg.value_or(0.0));
  }

  // step 2: markers
  for (const auto& mk : l->markers)
  {
    if (const auto* s = std::get_if<mm::marker_single>(&mk.kind))
    {
      if (const auto at = m_runner.resolve_cai(s->at, leg_id))
        add_item_cai(leg_id, true, s->object, *at, s->at.at ? s->at.at->elev_ft : std::nullopt, s->above_ground_ft, 0.0, 0.0, 0.0);
    }
    else if (const auto* r = std::get_if<mm::marker_ring>(&mk.kind))
    {
      const auto center = r->center ? m_runner.resolve_cai(*r->center, leg_id) : m_runner.leg_target_cai(leg_id);
      if (center)
        add_ring_cai(leg_id, r->object, *center, r->radius_m, r->count, r->above_ground_ft);
    }
  }

  // step 3: land_hover markers: a ring at the landing radius and one at the center
  for (const auto& t : l->tasks)
  {
    const auto* lh = std::get_if<mm::task_land_hover>(&t.kind);
    if (lh == nullptr)   // land / hover markers are always shown (FIXES D39)
      continue;
    const auto& objects = m_runner.mission_cai().objects;
    std::string object  = mm::k_default_marker_object;
    if (std::none_of(objects.begin(), objects.end(), [&](const mm::object_file& o) { return o.id == object; }))
      object = objects.empty() ? std::string{} : objects.front().id;
    if (object.empty())
    {
      m_problems.push_back("task " + t.id + ": markers need a 3D object (add one with the id \"marker\")");
      continue;
    }
    const auto   target = m_runner.resolve_cai(lh->at, leg_id);
    const double radius = lh->land && lh->land->radius_m ? *lh->land->radius_m : mm::k_default_land_radius_m;
    if (target)
    {
      add_item_cai(leg_id, true, object, *target, std::nullopt, std::nullopt, 0.0, 0.0, 0.0);
      add_ring_cai(leg_id, object, *target, radius, mm::k_land_hover_ring_count, std::nullopt);
    }
  }
  update_cai();
}

void scene_cai::remove_leg_items_cai(const std::string& leg_id)
{
  for (auto& it : m_items)
    if (it.leg == leg_id && it.instance != 0)
    {
      m_backend.destroy_cai(it.instance);
      it.instance = 0;
    }
  m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&](const item& it) { return it.leg == leg_id; }), m_items.end());
}

void scene_cai::update_cai()
{
  for (auto& it : m_items)
  {
    if (it.instance != 0 || it.failed || (it.is_marker && !m_markers_visible))
      continue;
    switch (m_backend.state_cai(it.file))
    {
      case mx::sim::load_state::ready:
        it.instance = m_backend.create_cai(it.file, it.pose);
        it.failed   = it.instance == 0;
        break;
      case mx::sim::load_state::failed:
        it.failed = true;
        m_problems.push_back("X-Plane could not load " + it.file);
        break;
      default:
        break;
    }
  }
}

void scene_cai::clear_cai()
{
  for (auto& it : m_items)
    if (it.instance != 0)
      m_backend.destroy_cai(it.instance);
  m_items.clear();
  m_files.clear();
  m_backend.unload_all_cai();
}

void scene_cai::reposition_all_cai()
{
  for (const auto& it : m_items)
    if (it.instance != 0)
      m_backend.move_cai(it.instance, it.pose);
}

void scene_cai::set_markers_visible_cai(bool visible)
{
  m_markers_visible = visible;
  if (!visible)
    for (auto& it : m_items)
      if (it.is_marker && it.instance != 0)
      {
        m_backend.destroy_cai(it.instance);
        it.instance = 0;
      }
  update_cai();
}

int scene_cai::shown_count_cai() const
{
  return static_cast<int>(std::count_if(m_items.begin(), m_items.end(), [](const item& it) { return it.instance != 0; }));
}

int scene_cai::waiting_count_cai() const
{
  return static_cast<int>(std::count_if(m_items.begin(), m_items.end(), [&](const item& it) {
    return it.instance == 0 && !it.failed && !(it.is_marker && !m_markers_visible);
  }));
}

} // namespace mx::engine
