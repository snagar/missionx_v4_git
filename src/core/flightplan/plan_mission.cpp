// =====================================================================================
// src/core/flightplan/plan_mission.cpp
// Developer: Snagar.Dev
//
// Role: see plan_mission.hpp (build 108).
// =====================================================================================

#include "core/flightplan/plan_mission.hpp"

#include <fstream>
#include <random>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/flightplan/plan_advanced.hpp"
#include "core/flightplan/simbrief.hpp"
#include "core/generate/leg_builder.hpp"
#include "core/generate/start_finder.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::flightplan
{

namespace
{

constexpr const char* k_route_word = "to";   // "KPDX to KSFO" (the plugin's font has no arrow sign; a file is read elsewhere too)
constexpr double      k_nm_m  = 1852.0;

generate::place airport_place_cai(const db::airport_row& row)
{
  generate::place target;
  target.kind    = generate::place_kind::airport;
  target.id      = generate::place_id_for_icao_cai(row.icao);
  target.name    = row.name.empty() ? row.icao : row.name;
  target.icao    = row.icao;
  target.lat     = row.lat;
  target.lon     = row.lon;
  target.elev_ft = row.elev_ft;
  target.source  = "X-Plane database";
  return target;
}

mission::text_block text_block_cai(const std::string& text)
{
  mission::text_block block;   // one entry per line
  block.how = mission::text_block::form::lines;
  std::size_t start = 0;
  while (start <= text.size())
  {
    const auto end = text.find('\n', start);
    block.lines.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return block;
}

// Generate's features around an airport, made sure to hold that airport's own boundary and
// runways (the features find "the airport at the point", which can miss when the datum is off
// its area)
generate::airport_features airport_features_cai(db::xp_queries_cai& queries, const generate::features_fn& features, const db::airport_row& row)
{
  auto found = features ? features(row.lat, row.lon, generate::k_features_radius_m) : generate::airport_features{};
  if (found.airport_id != row.id)
  {
    found.airport_id      = row.id;
    found.boundary        = queries.boundary_cai(row.id);
    found.airport_runways = queries.runways_cai(row.id);
  }
  return found;
}

std::string runway_note_cai(const plan_airport& end)
{
  return end.runway.empty() ? std::string{} : " runway " + end.runway;
}

} // namespace

std::string plan_mission_title_cai(const flight_plan& plan)
{
  const std::string flight = plan.simbrief.is_object() ? plan.simbrief.value(k_sb_flight, std::string{}) : std::string{};
  const std::string route  = fmt::format("{} {} {}", plan.from.icao, k_route_word, plan.to.icao);
  return flight.empty() ? route : flight + " " + route;
}

std::string plan_briefing_text_cai(const flight_plan& plan, const parsed_route& route)
{
  std::string text = fmt::format("Fly from {}{} to {}{}.", plan.from.icao, runway_note_cai(plan.from), plan.to.icao, runway_note_cai(plan.to));
  if (!plan.alternate.icao.empty())
    text += fmt::format(" Your alternate is {}: landing there ends the mission as diverted.", plan.alternate.icao);
  const std::string words = plan.route;
  if (!words.empty())
    text += fmt::format("\n\nRoute: {}", words);
  if (const double length = route.length_nm_cai(); length > 0.0)
    text += fmt::format(" ({:.0f} nm)", length);
  if (!route.sid.empty() || !route.star.empty())
    text += fmt::format("\nSID: {}  STAR: {}", route.sid.empty() ? "none" : route.sid, route.star.empty() ? "none" : route.star);
  if (plan.cruise_ft > 0)
    text += plan.cruise_ft >= 18000 ? fmt::format("\nCruise: FL{:03}", plan.cruise_ft / 100) : fmt::format("\nCruise: {} ft", plan.cruise_ft);
  if (const auto departure = departure_parts_cai(plan.departure_z))   // 114 fix1
    text += fmt::format("\nDeparture: {}", departure_short_cai(*departure));
  for (const auto* stage : { &plan.takeoff, &plan.cruise, &plan.descent })
    if (!stage->notes.empty())
      text += "\n\n" + stage->notes;
  // SimBrief's facts and METARs (when the plan came from SimBrief)
  if (plan.source == k_source_simbrief && plan.simbrief.is_object())
  {
    const auto&       sb    = plan.simbrief;
    const std::string units = sb.value(k_sb_units, std::string{}) == "lbs" ? "lb" : "kg";
    auto lmbda_line = [&](const char* label, const char* key, bool amount) {
      const std::string value = sb.value(key, std::string{});
      if (!value.empty())
        text += fmt::format("\n{}: {}{}", label, value, amount ? " " + units : std::string{});
    };
    text += "\n\nSimBrief:";
    lmbda_line("Aircraft", k_sb_aircraft, false);
    lmbda_line("Block fuel", k_sb_block_fuel, true);
    lmbda_line("Payload", k_sb_payload, true);
    for (const char* key : { k_sb_metar_from, k_sb_metar_to, k_sb_metar_alt })
      if (const std::string metar = sb.value(key, std::string{}); !metar.empty())
        text += "\n" + metar;
  }
  text += "\n\nWaypoints are a suggestion: ATC may give you other vectors. The mission ends when you park at the ramp, or with End now inside the airport.";
  return text;
}

plan_mission_result make_plan_mission_cai(db::xp_queries_cai& queries, const generate::features_fn& features, const plan_mission_request& request)
{
  plan_mission_result result;
  const auto&         plan = request.plan;
  if (!plan.has_ends_cai())
  {
    result.error = "Set the departure and the arrival first.";
    return result;
  }
  if (!queries.ready_cai())
  {
    result.error = "The airport database is not ready yet.";
    return result;
  }
  const auto from_row = queries.airport_by_icao_cai(plan.from.icao);
  const auto to_row   = queries.airport_by_icao_cai(plan.to.icao, from_row ? std::optional<double>(from_row->lat) : std::nullopt,
                                                    from_row ? std::optional<double>(from_row->lon) : std::nullopt);
  if (!from_row || !to_row)
  {
    result.error = fmt::format("{} is not an airport in the database.", !from_row ? plan.from.icao : plan.to.icao);
    return result;
  }
  const bool helicopter = request.plane && *request.plane == db::plane_category::helos;
  std::mt19937 rng(request.seed);

  // step 1: the start
  const auto kind  = request.start == plan_start::plane_position ? generate::start_kind::plane_position : generate::start_kind::chosen_airport;
  const auto found = generate::find_start_cai(queries, kind, request.plane_state, request.plane, plan.from.icao, rng);
  if (!found.start)
  {
    result.error = found.error.empty() ? std::string("No start was found.") : found.error;
    return result;
  }
  result.start_text = found.text;
  if (request.start == plan_start::plane_position)
  {
    const double away_nm = engine::distance_m_cai({ request.plane_state.lat, request.plane_state.lon }, { from_row->lat, from_row->lon }) / k_nm_m;
    if (away_nm > k_plan_start_near_nm)
      result.warnings.push_back(fmt::format("Your plane is {:.0f} nm from {}. The mission starts where you are.", away_nm, plan.from.icao));
  }

  // step 2: the mission around the leg (Generate's shell: the start, the markers)
  mission::mission made = generate::new_generated_mission_cai(generate::recipe_for_cai(generate::mission_type::ga_explore), *found.start, "");
  made.info.id         = k_plan_mission_id;
  made.info.title      = plan_mission_title_cai(plan);
  made.info.written_by = "Mission-X Flight plan";
  made.info.based_on.reset();
  if (request.plane)
    made.info.plane_type = db::plane_category_text_cai(*request.plane);
  mission::briefer_info briefer;
  briefer.text = text_block_cai(plan_briefing_text_cai(plan, request.route));
  made.briefer = briefer;

  // step 3: the leg to To (a ramp there for the plane)
  generate::leg_build_input input;
  input.role       = generate::leg_role::landing;
  input.target     = airport_place_cai(*to_row);
  input.leg_index  = 0;
  input.helicopter = helicopter;
  input.seed       = request.seed + 3u;
  const auto to_features = airport_features_cai(queries, features, *to_row);
  input.features   = &to_features;
  map::ramp_wish wish;
  wish.category    = request.plane;
  wish.use         = map::default_ramp_use_cai(request.plane);
  input.park_wish  = wish;
  generate::built_leg built = generate::build_leg_cai(input);
  built.leg.title  = fmt::format("{} {} {}", plan.from.icao, k_route_word, plan.to.icao);
  if (built.leg.target.park)
    result.park_text = fmt::format("{} ramp {}", plan.to.icao, built.leg.target.park->name.value_or("(no name)"));
  if (!built.land_warning.empty())
    result.warnings.push_back(built.land_warning);
  generate::add_built_leg_cai(made, std::move(built));

  // step 4: the alternate (its airport's area, as To's)
  if (!plan.alternate.icao.empty())
  {
    if (const auto alt_row = queries.airport_by_icao_cai(plan.alternate.icao, to_row->lat, to_row->lon))
    {
      mission::alternate_end alt;
      alt.icao = alt_row->icao;
      if (!alt_row->name.empty())
        alt.name = alt_row->name;
      const auto  alt_features = airport_features_cai(queries, features, *alt_row);
      std::string why;
      const auto  outline = generate::plane_airport_area_cai(alt_features, why);
      if (outline.size() >= 3)
      {
        mission::area_polygon polygon;
        for (const auto& corner : outline)
        {
          mission::point p;
          p.lat = corner.lat;
          p.lon = corner.lon;
          polygon.points.push_back(p);
        }
        alt.where.shape = polygon;
      }
      else
      {
        mission::area_circle circle;
        mission::center_ref  centre;
        mission::point       p;
        p.lat           = alt_row->lat;
        p.lon           = alt_row->lon;
        centre.at       = p;
        circle.center   = centre;
        circle.radius_m = generate::k_plane_area_radius_m;
        alt.where.shape = circle;
      }
      made.flight_plan.alternate = std::move(alt);
    }
    else
      result.warnings.push_back(fmt::format("The alternate {} is not in the database: no \"diverted\" ending.", plan.alternate.icao));
  }

  // step 5 (build 109): the Advanced settings: the start time, the payload and the fuel; the
  // briefing says what was set
  std::string advanced_text;
  if (const auto time = pick_start_time_cai(request.advanced, plan, from_row->lon, request.now_local, request.seed + 7u))
  {
    made.info.start_time = *time;
    advanced_text += fmt::format("\nStart time: {}", start_time_text_cai(*time));
  }
  else if (request.advanced.time == time_choice::plan_departure)
    result.warnings.push_back("The plan has no departure time: X-Plane's own time is used.");
  // 114: the weather
  made.info.weather = pick_mission_weather_cai(request.advanced, request.seed + 11u, &request.current_weather);
  if (made.info.weather)
    advanced_text += fmt::format("\nWeather: {}", weather_text_cai(*made.info.weather));
  else if (request.advanced.weather == mx::weather::weather_choice::store)
    result.warnings.push_back("X-Plane's weather could not be read: X-Plane's own weather is used.");
  made.start.payload_kg = start_payload_kg_cai(request.advanced, plan);
  made.start.fuel_kg    = start_fuel_kg_cai(request.advanced, plan);
  if (made.start.payload_kg)
    advanced_text += fmt::format("\nPayload: {} (crew {})", weight_text_cai(*made.start.payload_kg), request.advanced.crew);
  if (made.start.fuel_kg)
    advanced_text += fmt::format("\nFuel: {}", weight_text_cai(*made.start.fuel_kg));
  else if (request.advanced.weight_on && request.advanced.simbrief_fuel)
    result.warnings.push_back("The plan has no SimBrief fuel: the fuel stays as it is.");
  if (!advanced_text.empty() && made.briefer)
    made.briefer->text = text_block_cai(plan_briefing_text_cai(plan, request.route) + "\n" + advanced_text);

  // step 6: the GPS (opt-in): the .fms file next to the mission, loaded when it starts
  if (request.load_gps && !request.fms_text.empty())
  {
    mission::gps_options gps;
    gps.auto_load_to_fms = true;
    gps.fms_file         = k_plan_mission_fms;
    made.flight_plan.gps = gps;
  }
  LOG_INFO("flight plan: mission {} {} {}: start {}{}{}", plan.from.icao, k_route_word, plan.to.icao, result.start_text,
           result.park_text.empty() ? "" : ", park at " + result.park_text, made.flight_plan.alternate ? ", alternate " + plan.alternate.icao : "");
  result.made = std::move(made);
  return result;
}

std::filesystem::path save_plan_mission_cai(const mission::mission& made, const std::filesystem::path& missions_folder, const std::string& fms_text,
                                            std::string& error)
{
  const auto      folder = missions_folder / util::from_utf8_cai(k_plan_mission_folder);
  std::error_code fs_error;
  std::filesystem::create_directories(folder, fs_error);
  const auto file   = folder / k_plan_mission_file;
  const auto report = mission::io::save_mission_cai(made, file);
  if (report.error_count() > 0)
  {
    error = fmt::format("The mission could not be saved to {}.", util::to_utf8_cai(file));
    return {};
  }
  const auto fms = folder / k_plan_mission_fms;
  if (made.flight_plan.gps && made.flight_plan.gps->auto_load_to_fms.value_or(false) && !fms_text.empty())
  {
    std::ofstream out(fms, std::ios::binary | std::ios::trunc);
    out << fms_text;
    if (!out)
    {
      error = fmt::format("The route for the GPS could not be saved to {}.", util::to_utf8_cai(fms));
      return {};
    }
  }
  else
    std::filesystem::remove(fms, fs_error);   // an older one must not be loaded
  return file;
}

} // namespace mx::flightplan
