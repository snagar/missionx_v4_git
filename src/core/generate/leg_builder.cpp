// =====================================================================================
// core/generate/leg_builder.cpp
// Developer: Snagar.Dev
// build 84: see leg_builder.hpp.
// =====================================================================================

#include "core/generate/leg_builder.hpp"

#include <algorithm>
#include <cctype>
#include <random>

#include <fmt/format.h>

#include "core/generate/query_texts.hpp"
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

std::string leg_id_for_index_cai(int leg_index)
{
  return fmt::format("leg_{:02}", leg_index + 1);
}

std::string object_id_for_file_cai(std::string_view file)
{
  return safe_id_cai(file);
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
  leg.target.task = task.id;
  leg.target.name = target.name;
  if (!target.icao.empty())
    leg.target.icao = target.icao;

  // step 2: the messages (start, 2 nm before, done), worded in query_texts
  const std::string scenario_title = input.scenario_used != nullptr ? input.scenario_used->title : std::string{};
  const std::string story          = input.scenario_used != nullptr ? input.scenario_used->story : std::string{};
  const text_values values         = { { "name", target.name },
                                       { "detail", target.detail.empty() ? std::string(place_kind_label_cai(target.kind)) : target.detail },
                                       { "icao", target.icao },
                                       { "story", story },
                                       { "scenario", scenario_title } };
  auto lmbda_message = [&](const char* when) {
    mission::message made;
    made.id   = fmt::format("{}_{}", leg_id, when);
    std::string text = fill_text_cai(query_text_cai(fmt::format("{}{}_{}", k_text_leg_prefix, role, when)), values);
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
    if (input.role == leg_role::pickup && input.scenario_used != nullptr && !input.scenario_used->pickup.scenes.empty())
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
  if (!start.icao.empty())
    made.start.icao = start.icao;
  if (!start.name.empty())
    made.start.name = start.name;
  mission::briefer_info briefer;
  briefer.text = text_cai(story.empty() ? fmt::format("A {} mission from {}.", used.title, start.name) : std::string(story));
  made.briefer = briefer;
  return made;
}

} // namespace mx::generate
