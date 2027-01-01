// =====================================================================================
// src/core/flightplan/simbrief.cpp
// Developer: Snagar.Dev
//
// Role: see simbrief.hpp (build 107).
// =====================================================================================

#include "core/flightplan/simbrief.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

namespace mx::flightplan
{

namespace
{

using json = nlohmann::json;

// SimBrief writes every value as text; an empty one is "{}" (an empty object)
std::string text_of_cai(const json& node, const char* key)
{
  if (!node.is_object() || !node.contains(key))
    return {};
  const auto& value = node.at(key);
  if (value.is_string())
    return value.get<std::string>();
  if (value.is_number_integer())
    return std::to_string(value.get<long long>());
  if (value.is_number())
    return fmt::format("{}", value.get<double>());
  return {};
}

const json& child_cai(const json& node, const char* key)
{
  static const json k_empty = json::object();
  if (!node.is_object() || !node.contains(key))
    return k_empty;
  const auto& value = node.at(key);
  // a list of one or more (the alternate can be one): the first
  if (value.is_array())
    return value.empty() ? k_empty : value.front();
  return value;
}

std::optional<long long> number_of_cai(const std::string& text)
{
  if (text.empty() || !std::all_of(text.begin(), text.end(), [](unsigned char ch) { return std::isdigit(ch) != 0 || ch == '-'; }))
    return std::nullopt;
  try
  {
    return std::stoll(text);
  }
  catch (...)
  {
    return std::nullopt;
  }
}

// unix time -> "2026-12-19T20:55Z" (UTC; 114 fix1: the date too, so "the plan's departure" can use it)
std::string zulu_text_cai(long long unix_time)
{
  const std::time_t when = static_cast<std::time_t>(unix_time);
  std::tm           utc{};
#if defined(_WIN32)
  gmtime_s(&utc, &when);
#else
  gmtime_r(&when, &utc);
#endif
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}Z", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min);   // 114 fix1: with the date
}

plan_airport airport_of_cai(const json& node)
{
  plan_airport airport;
  airport.icao   = text_of_cai(node, "icao_code");
  airport.runway = text_of_cai(node, "plan_rwy");
  return airport;
}

} // namespace

bool simbrief_pilot_id_ok_cai(const std::string& pilot_id)
{
  return !pilot_id.empty() && pilot_id.size() <= k_simbrief_id_max_chars
         && std::all_of(pilot_id.begin(), pilot_id.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
}

std::string simbrief_url_cai(const std::string& pilot_id)
{
  return fmt::format(k_simbrief_url_format, pilot_id);
}

simbrief_result read_simbrief_cai(const std::string& body)
{
  simbrief_result result;
  const json      doc = json::parse(body, nullptr, false);
  if (doc.is_discarded() || !doc.is_object())
  {
    result.error = "SimBrief's answer is not readable (not JSON).";
    return result;
  }
  // "fetch": { "status": "Success" } or "Error: Unknown UserID" / "Error: No flight plan on file ..."
  const std::string status = text_of_cai(child_cai(doc, "fetch"), "status");
  if (status != "Success")
  {
    result.error = status.empty() ? std::string("SimBrief gave no flight plan.") : fmt::format("SimBrief: {}", status);
    return result;
  }
  const auto& general = child_cai(doc, "general");
  flight_plan plan;
  plan.source    = k_source_simbrief;
  plan.from      = airport_of_cai(child_cai(doc, "origin"));
  plan.to        = airport_of_cai(child_cai(doc, "destination"));
  plan.alternate = airport_of_cai(child_cai(doc, "alternate"));
  if (plan.from.icao.empty() || plan.to.icao.empty())
  {
    result.error = "SimBrief's plan has no departure or arrival airport.";
    return result;
  }
  plan.route = text_of_cai(general, "route");
  if (const auto feet = number_of_cai(text_of_cai(general, "initial_altitude")); feet && *feet > 0)
    plan.cruise_ft = static_cast<int>(*feet);
  if (const auto out = number_of_cai(text_of_cai(child_cai(doc, "times"), "sched_out")); out && *out > 0)
    plan.departure_z = zulu_text_cai(*out);
  const auto& params = child_cai(doc, "params");
  plan.airac         = text_of_cai(params, "airac");

  // the small read-only set (never the Pilot ID or the user id)
  const auto& aircraft = child_cai(doc, "aircraft");
  const auto& fuel     = child_cai(doc, "fuel");
  const auto& weights  = child_cai(doc, "weights");
  const auto& weather  = child_cai(doc, "weather");
  json        sb       = json::object();
  sb[k_sb_flight]       = text_of_cai(general, "icao_airline") + text_of_cai(general, "flight_number");
  sb[k_sb_aircraft]     = fmt::format("{} {}", text_of_cai(aircraft, "icaocode"), text_of_cai(aircraft, "name"));
  sb[k_sb_aircraft_icao] = text_of_cai(aircraft, "icaocode");   // 114 fix2
  sb[k_sb_registration] = text_of_cai(aircraft, "reg");
  sb[k_sb_cost_index]   = text_of_cai(general, "costindex");
  sb[k_sb_units]        = text_of_cai(params, "units");
  sb[k_sb_block_fuel]   = text_of_cai(fuel, "plan_ramp");
  sb[k_sb_trip_fuel]    = text_of_cai(fuel, "enroute_burn");
  sb[k_sb_reserve_fuel] = text_of_cai(fuel, "reserve");
  sb[k_sb_payload]      = text_of_cai(weights, "payload");
  sb[k_sb_takeoff_wt]   = text_of_cai(weights, "est_tow");
  sb[k_sb_metar_from]   = text_of_cai(weather, "orig_metar");
  sb[k_sb_metar_to]     = text_of_cai(weather, "dest_metar");
  sb[k_sb_metar_alt]    = text_of_cai(weather, "altn_metar");
  sb[k_sb_generated]    = text_of_cai(params, "time_generated");
  sb[k_sb_toc_wind]     = "";
  sb[k_sb_toc_oat]      = "";
  sb[k_sb_toc_isa_dev]  = "";
  sb[k_sb_toc_feet]     = "";
  sb[k_sb_toc_airway]   = "";
  const auto& navlog = child_cai(doc, "navlog");
  if (navlog.contains("fix") && navlog.at("fix").is_array())
    for (const auto& fix : navlog.at("fix"))
      if (text_of_cai(fix, "ident") == "TOC")
      {
        const std::string dir = text_of_cai(fix, "wind_dir"), speed = text_of_cai(fix, "wind_spd");
        sb[k_sb_toc_wind]     = dir.empty() ? std::string{} : dir + "/" + speed;
        sb[k_sb_toc_oat]      = text_of_cai(fix, "oat");
        sb[k_sb_toc_isa_dev]  = text_of_cai(fix, "oat_isa_dev");
        sb[k_sb_toc_feet]     = text_of_cai(fix, "altitude_feet");
        sb[k_sb_toc_airway]   = text_of_cai(fix, "via_airway");
        break;
      }
  plan.simbrief = std::move(sb);
  result.plan   = std::move(plan);
  return result;
}

std::string simbrief_cruise_notes_cai(const nlohmann::json& simbrief)
{
  if (!simbrief.is_object())
    return {};
  auto lmbda_text = [&simbrief](const char* key) { return simbrief.value(key, std::string{}); };
  std::string toc;
  if (const auto feet = number_of_cai(lmbda_text(k_sb_toc_feet)); feet && *feet > 0)
    toc += *feet >= 18000 ? fmt::format("FL{:03}", *feet / 100) : fmt::format("{} ft", *feet);
  auto lmbda_add = [&toc](const std::string& part) {
    if (!part.empty())
      toc += (toc.empty() ? "" : ", ") + part;
  };
  lmbda_add(lmbda_text(k_sb_toc_wind).empty() ? std::string{} : "wind " + lmbda_text(k_sb_toc_wind));
  lmbda_add(lmbda_text(k_sb_toc_oat).empty() ? std::string{} : "OAT " + lmbda_text(k_sb_toc_oat) + " \xC2\xB0" "C");
  if (const std::string isa = lmbda_text(k_sb_toc_isa_dev); !isa.empty())
    lmbda_add("ISA " + std::string(isa.rfind('-', 0) == 0 ? "" : "+") + isa);
  if (const std::string airway = lmbda_text(k_sb_toc_airway); !airway.empty() && airway != "DCT")
    lmbda_add("airway " + airway);
  std::string notes = toc.empty() ? std::string{} : "TOC: " + toc;
  if (const std::string ci = lmbda_text(k_sb_cost_index); !ci.empty())
    notes += (notes.empty() ? "" : "\n") + std::string("Cost index: ") + ci;
  return notes;
}

std::string simbrief_weight_text_cai(const std::string& amount, const std::string& units)
{
  constexpr double k_lb_per_kg = 2.2046226;
  const auto       value       = number_of_cai(amount);
  if (!value)
    return amount;
  const bool pounds = units == "lbs";
  const auto other  = static_cast<long long>(std::llround(pounds ? static_cast<double>(*value) / k_lb_per_kg : static_cast<double>(*value) * k_lb_per_kg));
  return pounds ? fmt::format("{} lb ({} kg)", *value, other) : fmt::format("{} kg ({} lb)", *value, other);
}

simbrief_aircraft simbrief_aircraft_cai(const nlohmann::json& simbrief)
{
  simbrief_aircraft plane;
  if (!simbrief.is_object())
    return plane;
  plane.text = simbrief.value(k_sb_aircraft, std::string{});
  plane.icao = simbrief.value(k_sb_aircraft_icao, std::string{});
  if (plane.icao.empty())
    plane.icao = plane.text.substr(0, plane.text.find(' '));
  while (!plane.text.empty() && plane.text.back() == ' ')
    plane.text.pop_back();
  while (!plane.text.empty() && plane.text.front() == ' ')
    plane.text.erase(plane.text.begin());
  return plane;
}

std::string icao_in_plane_name_cai(const std::string& name)
{
  const auto open  = name.rfind('(');
  const auto close = name.rfind(')');
  if (open == std::string::npos || close == std::string::npos || close <= open + 1 || close != name.size() - 1)
    return {};
  return name.substr(open + 1, close - open - 1);
}

} // namespace mx::flightplan
