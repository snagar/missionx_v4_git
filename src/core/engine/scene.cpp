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
    remove_leg_items_cai(leg, true);   // build 89: the rest stays until the mission ends
}

void scene_cai::place_done_legs_cai()
{
  for (const auto& status : m_runner.legs_cai())
    if (status.state == leg_state::success || status.state == leg_state::fail)
    {
      place_leg_items_cai(status.id);
      remove_leg_items_cai(status.id, true);
    }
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

double scene_cai::show_distance_cai(const std::string& object_id, std::optional<double> own_m, bool is_marker, bool* own) const
{
  if (own != nullptr)
    *own = true;
  if (own_m)
    return std::clamp(*own_m, mm::k_show_distance_min_m, mm::k_show_distance_max_m);
  for (const auto& o : m_runner.mission_cai().objects)
    if (o.id == object_id && o.show_distance_m)
      return std::clamp(*o.show_distance_m, mm::k_show_distance_min_m, mm::k_show_distance_max_m);
  if (own != nullptr)
    *own = false;
  return is_marker ? m_marker_show_m : mm::k_default_show_distance_m;   // build 98
}

void scene_cai::set_marker_show_distance_cai(double metres)
{
  metres = std::clamp(metres, mm::k_show_distance_min_m, mm::k_show_distance_max_m);
  if (std::abs(metres - m_marker_show_m) < 1.0)
    return;
  m_marker_show_m = metres;
  int changed = 0;
  for (auto& it : m_items)
    if (it.is_marker && !it.own_show)
    {
      it.show_m = metres;
      ++changed;
    }
  m_last_range_check = -1.0e9;   // check the ranges in the next update
  LOG_INFO("scene: target markers are shown within {:.0f} m ({} markers)", metres, changed);
}

void scene_cai::add_item_cai(const std::string& leg, bool is_marker, const std::string& object_id, const geo_point& where,
                             std::optional<double> elev_ft, std::optional<double> above_ground_ft, double heading, double pitch, double roll,
                             std::optional<double> show_distance_m, bool leg_only)
{
  // Nothing is probed or created here: update_cai() does that once the item is in range.
  item it;
  it.leg       = leg;
  it.is_marker = is_marker;
  it.leg_only  = leg_only && !leg.empty();
  it.name      = object_id;
  it.file      = file_for_cai(object_id);
  it.failed    = it.file.empty();
  it.pose      = { where.lat, where.lon, 0.0, std::fmod(heading + 360.0, 360.0), pitch, roll };
  it.show_m    = show_distance_cai(object_id, show_distance_m, is_marker, &it.own_show);
  if (elev_ft)
    it.pose.elev_m = *elev_ft * k_m_per_ft;   // a fixed height: never probed
  else
    it.above_ground_m = above_ground_ft.value_or(0.0) * k_m_per_ft;
  m_items.push_back(it);
  m_last_range_check = -1.0e9;   // check the ranges in the next update
}

void scene_cai::add_ring_cai(const std::string& leg, const std::string& object_id, const geo_point& center, double radius_m, int count,
                             std::optional<double> above_ground_ft, bool leg_only)
{
  count = std::clamp(count, mm::k_marker_ring_count_low, mm::k_marker_ring_count_high);
  for (int i = 0; i < count; ++i)
  {
    const double bearing = 360.0 * i / count;
    add_item_cai(leg, true, object_id, destination_cai(center, bearing, radius_m), std::nullopt, above_ground_ft, bearing, 0.0, 0.0, std::nullopt,
                 leg_only);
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
                 in.roll_deg.value_or(0.0), in.show_distance_m);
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
                 in.pitch_deg.value_or(0.0), in.roll_deg.value_or(0.0), in.show_distance_m,
                 in.keep.value_or(mm::item_keep::mission) == mm::item_keep::leg);   // build 89: stays by default
  }

  // step 2: markers
  for (const auto& mk : l->markers)
  {
    if (const auto* s = std::get_if<mm::marker_single>(&mk.kind))
    {
      if (const auto at = m_runner.resolve_cai(s->at, leg_id))
        add_item_cai(leg_id, true, s->object, *at, s->at.at ? s->at.at->elev_ft : std::nullopt,
                     s->above_ground_ft.value_or(mm::k_default_marker_agl_ft), 0.0, 0.0, 0.0, std::nullopt,   // 88 fix3: 60 ft by default
                     mk.keep.value_or(mm::item_keep::mission) == mm::item_keep::leg);   // build 89: stays by default
    }
    else if (const auto* r = std::get_if<mm::marker_ring>(&mk.kind))
    {
      const auto center = r->center ? m_runner.resolve_cai(*r->center, leg_id) : m_runner.leg_target_cai(leg_id);
      if (center)
        add_ring_cai(leg_id, r->object, *center, r->radius_m, r->count, r->above_ground_ft,
                     mk.keep.value_or(mm::item_keep::leg) == mm::item_keep::leg);   // build 89: a ring goes with its leg by default
    }
  }

  // step 3: land_hover markers: a ring at the landing radius and one at the center
  // (build 95: none when the exact spot is not known: the pilot searches for the scene)
  for (const auto& t : l->tasks)
  {
    if (l->unknown)
      break;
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
    const double hover  = lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : mm::k_default_hover_radius_m;
    // build 47: the rings use "ring_marker" (land_hover01) when the mission has it, else the marker object
    std::string ring_object = mm::k_default_ring_object;
    if (std::none_of(objects.begin(), objects.end(), [&](const mm::object_file& o) { return o.id == ring_object; }))
      ring_object = object;
    if (target)
    {
      add_item_cai(leg_id, true, object, *target, std::nullopt, mm::k_default_marker_agl_ft, 0.0, 0.0, 0.0);   // 88 fix3: 60 ft above the target
      if (lh->rings.value_or(true))   // build 47: opt out with "rings": false
      {
        add_ring_cai(leg_id, ring_object, *target, radius, radius > mm::k_land_ring_big_m ? mm::k_land_ring_count_big : mm::k_land_hover_ring_count,
                     std::nullopt);
        if (mm::hover_allowed_cai(*lh))   // 102 fix7: landing only: no hover ring
          add_ring_cai(leg_id, ring_object, *target, hover, mm::k_hover_ring_count, std::nullopt);
      }
    }
  }
  update_cai();
}

void scene_cai::remove_leg_items_cai(const std::string& leg_id, bool leg_only)
{
  auto lmbda_goes = [&](const item& it) { return it.leg == leg_id && (!leg_only || it.leg_only); };
  for (auto& it : m_items)
    if (lmbda_goes(it) && it.instance != 0)
    {
      m_backend.destroy_cai(it.instance);
      it.instance = 0;
    }
  m_items.erase(std::remove_if(m_items.begin(), m_items.end(), lmbda_goes), m_items.end());
}

void scene_cai::hide_item_cai(item& it)
{
  if (it.instance != 0)
    m_backend.destroy_cai(it.instance);
  it.instance = 0;
  it.refresh  = false;
}

void scene_cai::check_ranges_cai()
{
  const auto       plane = m_runner.sim_cai().plane_cai();
  const geo_point  p{ plane.lat, plane.lon };
  for (auto& it : m_items)
  {
    const double d     = distance_m_cai(p, { it.pose.lat, it.pose.lon });
    const double limit = it.instance != 0 ? it.show_m * (1.0 + k_scene_hide_margin) : it.show_m;
    it.in_range        = d <= limit;
    if (!it.in_range)
    {
      hide_item_cai(it);               // far away: no instance, no probe
      it.ground_wait_since = -1.0;
    }
  }
}

bool scene_cai::probe_ground_cai(item& it)
{
  if (!it.above_ground_m)
    return true;   // a fixed height
  const auto ground = m_backend.ground_elev_m_cai(it.pose.lat, it.pose.lon);
  LOG_TRACE(objects, "ground under {}: {}", it.name, ground ? fmt::format("{:.1f} m", *ground) : std::string("missed"));
  const double now  = m_runner.sim_cai().sim_time_sec_cai();
  if (!ground)
  {
    if (it.ground_wait_since < 0.0)
      it.ground_wait_since = now;
    else if (!it.ground_warned && now - it.ground_wait_since >= k_ground_wait_sec)
    {
      it.ground_warned = true;
      m_problems.push_back("no ground height under " + it.name + " yet (the scenery there is not loaded?): not shown until it is found");
    }
    return false;
  }
  it.pose.elev_m       = *ground + *it.above_ground_m;
  it.ground_wait_since = -1.0;
  return true;
}

void scene_cai::update_cai()
{
  const auto& sim = m_runner.sim_cai();
  if (!sim.is_ready_cai())
    return;   // nothing is read before X-Plane is ready (FIXES X1)

  // step 1: which items are in range (twice a second)
  const double now        = sim.sim_time_sec_cai();
  const bool   range_tick = now - m_last_range_check >= k_scene_range_check_sec || now < m_last_range_check;
  if (range_tick)
  {
    m_last_range_check = now;
    check_ranges_cai();
  }

  // step 2: visible items queued by a scenery load: probe again, move (in batches)
  int budget = k_scene_batch_size;
  for (auto& it : m_items)
  {
    if (budget <= 0)
      return;
    if (!it.refresh || it.instance == 0)
      continue;
    it.refresh = false;
    --budget;
    if (probe_ground_cai(it))
      m_backend.move_cai(it.instance, it.pose);
    else
      hide_item_cai(it);   // the ground is gone for now: wait for it again
  }

  // step 3: items in range without an instance: load state, ground, create (in batches)
  for (auto& it : m_items)
  {
    if (budget <= 0)
      return;
    if (it.instance != 0 || it.failed || !it.in_range || hidden_marker_cai(it))
      continue;
    if (it.ground_wait_since >= 0.0 && !range_tick)
      continue;   // waiting for the ground: probe again twice a second, not every frame
    switch (m_backend.state_cai(it.file))
    {
      case mx::sim::load_state::ready:
        --budget;
        if (!probe_ground_cai(it))
          break;   // tried again in a later frame
        it.instance = m_backend.create_cai(it.file, it.pose);
        it.failed   = it.instance == 0;
        LOG_TRACE(objects, "{} ({}): {} at {:.6f}, {:.6f}, {:.1f} m", it.name, it.file, it.failed ? "create failed" : "shown", it.pose.lat, it.pose.lon,
                  it.pose.elev_m);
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

void scene_cai::refresh_visible_cai()
{
  // build 91: every shown object probes again (the ones not shown probe when they are)
  int marked = 0;
  for (auto& it : m_items)
    if (it.instance != 0)
    {
      it.refresh = true;
      ++marked;
    }
  LOG_DEBUG("objects: the scenery loaded: {} shown objects probe their ground again", marked);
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
    return it.instance == 0 && !it.failed && it.in_range && !hidden_marker_cai(it) && it.ground_wait_since < 0.0;
  }));
}

int scene_cai::far_count_cai() const
{
  return static_cast<int>(std::count_if(m_items.begin(), m_items.end(), [&](const item& it) {
    return !it.failed && !it.in_range && !hidden_marker_cai(it);
  }));
}

int scene_cai::ground_wait_count_cai() const
{
  return static_cast<int>(std::count_if(m_items.begin(), m_items.end(), [&](const item& it) {
    return it.instance == 0 && !it.failed && it.in_range && !hidden_marker_cai(it) && it.ground_wait_since >= 0.0;
  }));
}

} // namespace mx::engine
