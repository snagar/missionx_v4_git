// =====================================================================================
// core/generate/leg_builder.cpp
// Developer: Snagar.Dev
// build 84: see leg_builder.hpp.
// =====================================================================================

#include "core/generate/leg_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <string_view>
#include <random>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/generate/query_texts.hpp"
#include "core/mission/defaults.hpp"
#include "core/mission/io/random_pack.hpp"
#include "core/log/log.hpp"

namespace mx::generate
{

namespace
{

// "a b-c" -> "a_b_c": the schema's ids are a-z, 0-9, "_"
std::string safe_id_cai(std::string_view text)
{
  std::string id;
  for (const char raw : text)
  {
    const auto letter = static_cast<unsigned char>(raw);
    if (std::isalnum(letter) != 0)
      id += static_cast<char>(std::tolower(letter));
    else if (!id.empty() && id.back() != '_')
      id += '_';
  }
  while (!id.empty() && id.back() == '_')
    id.pop_back();
  return id.empty() ? std::string("x") : id;
}

mission::text_block text_cai(std::string text)
{
  mission::text_block block;
  block.how   = mission::text_block::form::single;
  block.lines = { std::move(text) };
  return block;
}

mission::action play_cai(const std::string& message_id)
{
  mission::action made;
  made.kind = mission::action_play_message{ message_id };
  return made;
}

mission::point point_cai(double lat, double lon)
{
  mission::point made;
  made.lat = lat;
  made.lon = lon;
  return made;
}

} // namespace

bool pickup_fell_back_cai(leg_role role, const place& target)
{
  return role == leg_role::pickup && target.kind != place_kind::osm_spot;
}

std::string leg_id_for_index_cai(int leg_index)
{
  return fmt::format("leg_{:02}", leg_index + 1);
}

std::string object_id_for_file_cai(std::string_view file)
{
  return safe_id_cai(file);
}

std::optional<engine::geo_point> off_runway_target_cai(const engine::geo_point& datum, const airport_features& features, std::string& why)
{
  why.clear();
  if (features.runways.empty())
    return std::nullopt;
  // the runway nearest the airport's point (by its middle)
  auto lmbda_middle = [](const runway_strip& runway) {
    return engine::geo_point{ (runway.end1.lat + runway.end2.lat) * 0.5, (runway.end1.lon + runway.end2.lon) * 0.5 };
  };
  const runway_strip* nearest   = nullptr;
  double              nearest_m = 0.0;
  for (const auto& runway : features.runways)
    if (const double away_m = engine::distance_m_cai(datum, lmbda_middle(runway)); nearest == nullptr || away_m < nearest_m)
    {
      nearest   = &runway;
      nearest_m = away_m;
    }
  const auto   middle  = lmbda_middle(*nearest);
  const double along   = engine::bearing_deg_cai(nearest->end1, nearest->end2);
  const double offset  = std::max(nearest->width_m, 10.0) * 0.5 + k_target_beside_runway_m;
  const auto   right   = engine::destination_cai(middle, std::fmod(along + 90.0, 360.0), offset);
  const auto   left    = engine::destination_cai(middle, std::fmod(along + 270.0, 360.0), offset);
  // the side away from the other runways (their middles); one runway: the right side
  double right_room = 0.0;
  double left_room  = 0.0;
  for (const auto& runway : features.runways)
    if (&runway != nearest)
    {
      right_room += engine::distance_m_cai(right, lmbda_middle(runway));
      left_room += engine::distance_m_cai(left, lmbda_middle(runway));
    }
  const bool use_left = left_room > right_room;
  why = fmt::format("beside runway {} ({:.0f} m off its middle)", nearest->name, offset);
  return use_left ? left : right;
}

std::string search_hint_kind_cai(const place& target)
{
  if (target.kind != place_kind::osm_spot)
    return "place";
  std::string detail = target.detail;
  std::transform(detail.begin(), detail.end(), detail.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
  for (const char* word : { "path", "track", "footway", "bridleway", "trail", "piste" })
    if (detail.find(word) != std::string::npos)
      return "trail";
  return "road";
}

bool mission_is_generated_cai(const mission::mission& made)
{
  if (made.info.id.rfind(k_generated_mission_prefix, 0) == 0)
    return true;
  return made.info.based_on && mission_type_from_key_cai(*made.info.based_on).has_value();
}

std::optional<mission::park_spot> park_for_target_cai(const place& target, const airport_features& features, const map::ramp_wish& wish,
                                                      std::uint32_t seed, std::string& why)
{
  why.clear();
  if (target.kind == place_kind::start_point && target.heading_deg && !target.detail.empty())
  {
    // the mission started at a ramp: back to it
    mission::park_spot park;
    park.lat         = target.lat;
    park.lon         = target.lon;
    park.heading_deg = target.heading_deg;
    park.name        = target.detail;
    why              = fmt::format("ramp {}: where the mission started", target.detail);
    return park;
  }
  const bool at_airport = target.kind == place_kind::airport || target.kind == place_kind::heliport || target.kind == place_kind::helipad ||
                          (target.kind == place_kind::start_point && !target.icao.empty());
  if (!at_airport || features.ramp_rows.empty())
  {
    why = at_airport ? "no ramps read around the airport" : "";
    return std::nullopt;
  }
  // the target airport's ramps: the airport of the nearest ramp, its ramps near the target
  const engine::geo_point at{ target.lat, target.lon };
  std::int64_t            airport_id = 0;
  double                  nearest_m  = k_park_search_m;
  for (const auto& row : features.ramp_rows)
    if (const double away_m = engine::distance_m_cai(at, { row.lat, row.lon }); away_m < nearest_m)
    {
      nearest_m  = away_m;
      airport_id = row.airport_id;
    }
  std::vector<db::ramp_row> ramps;
  for (const auto& row : features.ramp_rows)
    if (row.airport_id == airport_id && engine::distance_m_cai(at, { row.lat, row.lon }) <= k_park_search_m)
      ramps.push_back(row);
  std::mt19937 rng(seed);
  const auto   pick = map::pick_ramp_for_cai(ramps, wish, rng);
  why               = pick.why;
  if (!pick.index)
    return std::nullopt;
  const auto&        ramp = ramps[*pick.index];
  mission::park_spot park;
  park.lat         = ramp.lat;
  park.lon         = ramp.lon;
  park.heading_deg = ramp.heading_deg;
  if (!ramp.name.empty())
    park.name = ramp.name;
  why = fmt::format("{} {}: {} (of {} at the airport)", ramp.is_helipad ? "helipad" : "ramp", ramp.name.empty() ? "(no name)" : ramp.name, pick.why,
                    ramps.size());
  return park;
}

built_leg build_leg_cai(const leg_build_input& input)
{
  built_leg   built;
  const auto& target = input.target;
  const auto  leg_id = leg_id_for_index_cai(input.leg_index);
  const char* role   = leg_role_key_cai(input.role);
  auto&       leg    = built.leg;
  leg.id             = leg_id;
  leg.title          = fmt::format("{}: {}", leg_role_label_cai(input.role), target.name);

  // step 1: the task (the leg's target)
  mission::task task;
  task.id = leg_id + "_arrive";
  if (input.helicopter)
  {
    // build 93: the land / hover rings use "ring_marker": the mission gets it only with such a task
    mission::object_file ring;
    ring.id   = mission::k_default_ring_object;
    ring.file = mission::io::k_default_ring_file;
    built.objects.push_back(ring);
    mission::task_land_hover land_hover;
    land_hover.at.at = point_cai(target.lat, target.lon);
    mission::land_rule land;
    if (input.role == leg_role::pickup && target.kind == place_kind::osm_spot)
      land.radius_m = k_pickup_land_radius_m;
    else if (target.kind == place_kind::airport || target.kind == place_kind::start_point)
      land.radius_m = k_airport_land_radius_m;
    else
      land.radius_m = k_helipad_land_radius_m;
    land_hover.land = land;
    task.kind       = land_hover;
  }
  else
  {
    mission::task_location on_ground;
    mission::area_circle   circle;
    mission::center_ref    centre;
    centre.at        = point_cai(target.lat, target.lon);
    circle.center    = centre;
    circle.radius_m  = k_plane_area_radius_m;
    on_ground.where.shape = circle;
    on_ground.on_ground   = true;
    on_ground.hold_sec    = k_plane_hold_sec;
    task.kind             = on_ground;
  }
  leg.tasks.push_back(task);
  // build 89: a plane's leg gets the target marker too (a helicopter's land / hover task has its own)
  if (!input.helicopter)
  {
    mission::marker target_marker;
    target_marker.kind = mission::marker_single{ mission::k_default_marker_object, mission::center_ref{}, std::nullopt };
    leg.markers.push_back(target_marker);
  }
  leg.target.task = task.id;
  leg.target.name = target.name;
  // build 92: the ramp to park at
  if (input.park_wish && input.features != nullptr)
  {
    std::string why;
    leg.target.park = park_for_target_cai(target, *input.features, *input.park_wish, input.seed + 7u, why);
    if (!why.empty())
      LOG_INFO("generate: {} parks at {}", leg_id, leg.target.park ? why : "no ramp (" + why + ")");
  }
  if (!target.icao.empty())
    leg.target.icao = target.icao;
  // build 96: a plane's target is never on the runway: over the ramp to park at, else beside the runway
  const bool at_airport = target.kind == place_kind::airport || (target.kind == place_kind::start_point && !target.icao.empty());
  if (!input.helicopter && at_airport)
  {
    std::string                      why;
    std::optional<engine::geo_point> spot;
    if (leg.target.park)
    {
      spot = engine::geo_point{ leg.target.park->lat, leg.target.park->lon };
      why  = fmt::format("over the ramp {}", leg.target.park->name.value_or("to park at"));
    }
    else if (input.features != nullptr)
      spot = off_runway_target_cai({ target.lat, target.lon }, *input.features, why);
    if (spot)
      if (auto* on_ground = std::get_if<mission::task_location>(&leg.tasks.front().kind))
        if (auto* circle = std::get_if<mission::area_circle>(&on_ground->where.shape))
        {
          mission::center_ref moved;
          moved.at       = point_cai(spot->lat, spot->lon);
          circle->center = moved;
          LOG_INFO("generate: {} target: {} ({:.0f} m from the airport's point)", leg_id, why,
                   engine::distance_m_cai({ target.lat, target.lon }, *spot));
        }
  }
  // build 95: the exact spot is not known: a search marker near it (no marker or rings at the scene)
  const bool unknown = target.search_at.has_value();
  if (unknown)
  {
    mission::unknown_location search;
    search.lat = target.search_at->first;
    search.lon = target.search_at->second;
    leg.unknown = search;
    mission::object_file marker_file;
    marker_file.id   = k_search_marker_object;
    marker_file.file = k_search_marker_file;
    built.objects.push_back(marker_file);
    mission::marker     search_marker;
    mission::center_ref search_centre;
    search_centre.at   = point_cai(search.lat, search.lon);
    search_marker.kind = mission::marker_single{ k_search_marker_object, search_centre, std::nullopt };   // 60 ft up, as the other markers
    leg.markers.push_back(search_marker);
  }

  // step 2: the messages (start, 2 nm before, done), worded in query_texts
  const std::string scenario_title = input.scenario_used != nullptr ? input.scenario_used->title : std::string{};
  const std::string story          = input.scenario_used != nullptr ? input.scenario_used->story : std::string{};
  const text_values values         = { { "name", target.name },
                                       { "detail", target.detail.empty() ? std::string(place_kind_label_cai(target.kind)) : target.detail },
                                       { "icao", target.icao },
                                       { "story", story },
                                       { "scenario", scenario_title } };
  const bool fell_back = pickup_fell_back_cai(input.role, target);   // build 88: its own messages
  auto lmbda_message = [&](const char* when) {
    mission::message made;
    made.id   = fmt::format("{}_{}", leg_id, when);
    std::string text_name = fell_back ? fmt::format("{}{}_airport_{}", k_text_leg_prefix, role, when)
                                      : fmt::format("{}{}_{}", k_text_leg_prefix, role, when);
    // build 95: an unknown spot: its own start, and a vague hint at 2 nm (one of a few)
    if (unknown && std::string_view(when) == "start")
      text_name = fmt::format("{}{}_unknown_start", k_text_leg_prefix, role);
    else if (unknown && std::string_view(when) == "near")
      text_name = fmt::format("{}{}_unknown_near_{}_{}", k_text_leg_prefix, role, search_hint_kind_cai(target),
                              1 + static_cast<int>(input.seed % static_cast<std::uint32_t>(k_search_hint_variants)));
    std::string text = fill_text_cai(query_text_cai(text_name), values);
    // an empty {story} leaves a space at the front
    text.erase(0, text.find_first_not_of(' '));
    made.text = text_cai(std::move(text));
    return made;
  };
  built.messages.push_back(lmbda_message("start"));
  built.messages.push_back(lmbda_message("near"));
  built.messages.push_back(lmbda_message("done"));
  leg.on_start.push_back(play_cai(built.messages[0].id));
  leg.on_success.push_back(play_cai(built.messages[2].id));

  // step 3: the "2 nm" trigger, only while this leg runs
  mission::trigger near;
  near.id = leg_id + "_near";
  mission::area_circle near_circle;
  mission::center_ref  near_centre;
  near_centre.leg_target = leg_id;
  near_circle.center     = near_centre;
  near_circle.radius_nm  = k_near_message_nm;
  near.when.where.shape  = near_circle;
  near.active_in_legs    = { leg_id };
  near.repeat            = false;
  near.actions.push_back(play_cai(built.messages[1].id));
  built.triggers.push_back(near);

  // step 4: 3D objects: the accident scene at a pick-up, an ambulance at the hospital
  std::vector<placed_object> placed;
  if (input.data != nullptr)
  {
    std::mt19937 scene_rng(input.seed);
    if (fell_back)
    {
      // build 88: no accident scene at an airport: the ambulance waits beside the pad
      const auto beside = engine::destination_cai({ target.lat, target.lon }, k_fallback_ambulance_deg, k_fallback_ambulance_m);
      placed = place_scene_cai(input.data->hospital_scene, *input.data, beside.lat, beside.lon, std::nullopt, scene_rng);
      built.summary = "no scene (an airport), an ambulance";
    }
    else if (input.role == leg_role::pickup && input.scenario_used != nullptr && !input.scenario_used->pickup.scenes.empty())
    {
      const auto&                                names = input.scenario_used->pickup.scenes;
      std::uniform_int_distribution<std::size_t> pick_name(0, names.size() - 1);
      const std::string&                         scene_name = names[pick_name(scene_rng)];
      if (const auto found = input.data->scenes.find(scene_name); found != input.data->scenes.end())
        placed = place_scene_cai(found->second, *input.data, target.lat, target.lon, target.way_bearing_deg, scene_rng);
      else
        LOG_WARN("generate: leg {}: no scene \"{}\" in the Medevac data", leg_id, scene_name);
      built.summary = fmt::format("scene {}", scene_name);
    }
    else if (input.role == leg_role::hospital)
      placed = place_scene_cai(input.data->hospital_scene, *input.data, target.lat, target.lon, std::nullopt, scene_rng);
  }
  // build 89: off runways, helipads and ramps
  if (input.features != nullptr && !placed.empty())
  {
    safe_scene safe = make_scene_safe_cai(std::move(placed), *input.features);
    placed          = std::move(safe.objects);
    built.scene_note = safe.note;
    if (!safe.note.empty())
      LOG_INFO("generate: {}: {}", leg_id, safe.note);
  }
  for (const auto& object : placed)
  {
    const std::string object_id = object_id_for_file_cai(object.file);
    if (std::none_of(built.objects.begin(), built.objects.end(), [&](const mission::object_file& known) { return known.id == object_id; }))
    {
      mission::object_file file;
      file.id   = object_id;
      file.file = object.file;
      built.objects.push_back(file);
    }
    mission::instance instance;
    instance.id          = fmt::format("{}_{}_{}", leg_id, safe_id_cai(object.name), leg.instances.size() + 1);
    instance.object      = object_id;
    instance.at.at       = point_cai(object.lat, object.lon);
    instance.heading_deg = object.heading_deg;
    instance.roll_deg    = object.roll_deg;
    leg.instances.push_back(instance);
  }

  built.summary = fmt::format("{} {} \"{}\" ({}): {} task, {} messages, {} objects{}", leg_id, role, target.name, place_kind_key_cai(target.kind),
                              input.helicopter ? "land / hover" : "on the ground", built.messages.size(), leg.instances.size(),
                              built.summary.empty() ? std::string{} : ", " + built.summary);
  LOG_INFO("generate: built {}", built.summary);
  return built;
}

void add_built_leg_cai(mission::mission& target_mission, built_leg built)
{
  for (auto& file : built.objects)
    if (std::none_of(target_mission.objects.begin(), target_mission.objects.end(), [&](const mission::object_file& known) { return known.id == file.id; }))
      target_mission.objects.push_back(std::move(file));
  for (auto& message : built.messages)
    target_mission.messages.push_back(std::move(message));
  for (auto& trigger : built.triggers)
    target_mission.triggers.push_back(std::move(trigger));
  target_mission.flight_plan.legs.push_back(std::move(built.leg));
}

mission::mission new_generated_mission_cai(const recipe& used, const place& start, std::string_view story)
{
  mission::mission made;
  made.info.id         = fmt::format("generated_{}", mission_type_key_cai(used.type));
  made.info.title      = fmt::format("{} from {}", used.title, start.icao.empty() ? start.name : start.icao);
  made.info.written_by = "Mission-X Generate";
  made.info.based_on   = mission_type_key_cai(used.type);
  if (used.plane)
    made.info.plane_type = db::plane_category_text_cai(*used.plane);
  made.start.lat = start.lat;
  made.start.lon = start.lon;
  // build 96: a ramp start keeps its heading: any start moves the plane there (v3's rule: more than
  // 20 m away, or in the air); an air start has none: the plane is never moved
  if (start.heading_deg)
    made.start.heading_deg = start.heading_deg;
  if (!start.icao.empty())
    made.start.icao = start.icao;
  if (!start.name.empty())
    made.start.name = start.name;
  // build 88: the target markers (the land / hover markers use "marker" and "ring_marker"; without
  // them the mission's first object, such as a person of a scene, was used)
  // build 93: "ring_marker" comes with the first land / hover leg (build_leg_cai)
  {
    mission::object_file file;
    file.id   = mission::k_default_marker_object;
    file.file = mission::io::k_default_marker_file;
    made.objects.push_back(file);
  }
  mission::briefer_info briefer;
  briefer.text = text_cai(story.empty() ? fmt::format("A {} mission from {}.", used.title, start.name) : std::string(story));
  made.briefer = briefer;
  return made;
}

} // namespace mx::generate
