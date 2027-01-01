#pragma once
// =====================================================================================
// src/core/flightplan/simbrief.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 107: the pilot's latest SimBrief flight plan (docs/FLIGHT_PLAN_DESIGN.md 6). The
//   address is SimBrief's public fetcher with the Pilot ID (as v3, here with "&json=1"). The
//   answer's text becomes our flight_plan: From / To / Alternate with the planned runways, the
//   route text, the cruise altitude, the departure time (Z), the AIRAC, and a small read-only set
//   in flight_plan::simbrief (the Cruise stage's "SimBrief" part).
//
//   The Pilot ID is never logged and never kept in the plan (the answer has it: not copied).
//
// Functions:
//   simbrief_pilot_id_ok_cai() - digits only, 1 to k_simbrief_id_max_chars.
//   simbrief_url_cai()         - the fetcher's address for a Pilot ID.
//   read_simbrief_cai()        - the answer's JSON -> a plan, or an error in plain words.
// =====================================================================================

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "core/flightplan/flight_plan.hpp"

namespace mx::flightplan
{

inline constexpr const char* k_simbrief_url_format    = "https://www.simbrief.com/api/xml.fetcher.php?userid={}&json=1";
inline constexpr std::size_t k_simbrief_id_max_chars  = 12;
inline constexpr std::size_t k_simbrief_max_body      = 8 * 1024 * 1024;   // a long flight's plan is large (the sample: 0.5 MB)
inline constexpr long        k_simbrief_timeout_s     = 20;

// the keys of flight_plan::simbrief (all text; "" when SimBrief gave none)
inline constexpr const char* k_sb_flight       = "flight";
inline constexpr const char* k_sb_aircraft     = "aircraft";        // "B738 B737-800"
inline constexpr const char* k_sb_aircraft_icao = "aircraft_icao";  // 114 fix2: "B738" (to compare with X-Plane's plane)
inline constexpr const char* k_sb_registration = "registration";
inline constexpr const char* k_sb_cost_index   = "cost_index";
inline constexpr const char* k_sb_units        = "units";           // "kgs" / "lbs"
inline constexpr const char* k_sb_block_fuel   = "block_fuel";
inline constexpr const char* k_sb_trip_fuel    = "trip_fuel";
inline constexpr const char* k_sb_reserve_fuel = "reserve_fuel";
inline constexpr const char* k_sb_payload      = "payload";
inline constexpr const char* k_sb_takeoff_wt   = "takeoff_weight";
inline constexpr const char* k_sb_toc_wind     = "toc_wind";        // "237/81"
inline constexpr const char* k_sb_toc_oat      = "toc_oat";         // degrees C
inline constexpr const char* k_sb_toc_isa_dev  = "toc_isa_dev";
inline constexpr const char* k_sb_toc_feet     = "toc_feet";        // 108 fix2: the top of climb's altitude
inline constexpr const char* k_sb_toc_airway   = "toc_airway";      // 108 fix2: the airway there ("" = none)
inline constexpr const char* k_sb_metar_from   = "metar_from";
inline constexpr const char* k_sb_metar_to     = "metar_to";
inline constexpr const char* k_sb_metar_alt    = "metar_alternate";
inline constexpr const char* k_sb_generated    = "generated";       // when SimBrief made it (unix time, text)

struct simbrief_result
{
  std::optional<flight_plan> plan;
  std::string                error;   // plain words when there is no plan
};

bool           simbrief_pilot_id_ok_cai(const std::string& pilot_id);
std::string    simbrief_url_cai(const std::string& pilot_id);
simbrief_result read_simbrief_cai(const std::string& body);
// 108 fix2: the Cruise notes from SimBrief (as v3, with the cost index): the top of climb's
// altitude, wind, OAT, ISA deviation and airway, and the cost index; "" when there is nothing
std::string    simbrief_cruise_notes_cai(const nlohmann::json& simbrief);
// a weight both ways: "2298 kg (5066 lb)" or "5066 lb (2298 kg)"; units "kgs" / "lbs"
std::string    simbrief_weight_text_cai(const std::string& amount, const std::string& units);

// 114 fix2: SimBrief's plane in a plan ("simbrief" block): its type and its text ("FA8X FALCON 8X");
// empty when the plan did not come from SimBrief. Older plans: the type is the text's first word.
struct simbrief_aircraft
{
  std::string icao;
  std::string text;
};
simbrief_aircraft simbrief_aircraft_cai(const nlohmann::json& simbrief);
// "Cessna Citation X (C750)" -> "C750" (X-Plane's plane name ends with its type); "" when none
std::string icao_in_plane_name_cai(const std::string& name);

} // namespace mx::flightplan
