// =====================================================================================
// src/core/flightplan/plan_advanced.hpp
// Developer: Snagar.Dev
//
// Role: build 109: the "Advanced settings" of Build a mission: when the mission starts (the
//       date and the time) and what the plane carries (crew, payload, fuel). Every option is
//       off by default: X-Plane's own time, weight and weather stay as they are.
//
//   advanced_options          - what the pilot chose (kept in the settings as JSON text).
//   advanced_to_json_cai()    - the options as JSON (the settings file).
//   advanced_from_json_cai()  - back again (unknown or bad values keep the defaults).
//   pick_start_time_cai()     - the mission's start date and time (local time at From), or
//                               nothing for X-Plane's own time.
//   start_payload_kg_cai()    - the payload to load (crew and cargo), or nothing.
//   start_fuel_kg_cai()       - the fuel to load (SimBrief's block fuel), or nothing.
//   simbrief_kg_cai()         - a SimBrief amount in kg (its units: "kgs" / "lbs").
//   parse_weight_kg_cai()     - "85", "85 kg", "187 lb" in kg.
//   weight_text_cai()         - "85 kg (187 lb)".
//   advanced_summary_cai()    - one line for the Build row ("Time: X-Plane's own · Weight: off").
//   start_time_text_cai()     - "21 Jun, 10:00 (local)".
//
// Reusable by Generate: nothing here knows the Flight plan page.
// =====================================================================================

#pragma once

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>

#include "core/flightplan/flight_plan.hpp"
#include "core/mission/types.hpp"
#include "core/weather/weather_sets.hpp"

namespace mx::flightplan
{

inline constexpr double k_crew_kg_default = 85.0;   // one crew member (SimBrief does not count the crew)
inline constexpr double k_lb_per_kg       = 2.2046226;
inline constexpr double k_weight_max_kg   = 500000.0; // above this a typed weight is a mistake

// When the mission starts.
enum class time_choice : int
{
  xplane         = 0,   // X-Plane's own date and time (default)
  plan_departure = 1,   // the plan's departure (Zulu), as local time at From
  computer       = 2,   // the computer's date and time
  any_time       = 3,   // a random day and hour (night hours only when asked)
  exact          = 4,   // a day and a time the pilot types
  preferred      = 5,   // a random day in the chosen months, in the chosen part of the day
};

// build 111: the parts of the day, as bits (several can be chosen; none = any hour)
enum class day_part : int
{
  morning   = 0,   // 06:00 - 11:59
  afternoon = 1,   // 12:00 - 16:59
  evening   = 2,   // 17:00 - 20:59
  night     = 3,   // 21:00 - 05:59
};
inline constexpr int k_day_part_count = 4;
inline constexpr std::uint8_t day_part_bit_cai(day_part part) { return static_cast<std::uint8_t>(1u << static_cast<int>(part)); }

struct advanced_options
{
  // the date and time
  time_choice   time{ time_choice::xplane };
  int           exact_day_of_year{ 172 };    // exact: 21 June
  int           exact_hour{ 10 };
  int           exact_minute{ 0 };
  std::uint16_t months{ 0 };                 // preferred: bit 0 = January ... bit 11 = December; 0 = any month
  std::uint8_t  parts{ 0 };                  // 111: any_time and preferred: day_part bits; 0 = any hour
  // the weight
  bool          weight_on{ false };          // off: X-Plane's own payload and fuel
  int           crew{ 1 };
  double        crew_kg{ k_crew_kg_default };   // each
  bool          own_payload{ false };        // cargo the pilot types (plans without SimBrief)
  double        payload_kg{ 0.0 };
  bool          simbrief_payload{ false };   // SimBrief's payload (the crew is added)
  bool          simbrief_fuel{ false };      // SimBrief's block fuel
  bool          own_fuel{ false };           // build 110: fuel the pilot types (when SimBrief's is not used)
  double        fuel_kg{ 0.0 };
  // 114: the weather (as v3)
  mx::weather::weather_choice weather{ mx::weather::weather_choice::xplane };
  std::uint16_t weather_sets{ 0 };                                     // predefined: bit n = set n; 0 = any
  std::uint8_t  change_modes{ mx::weather::k_default_change_modes };   // bit n = change mode n; 0 = any
};

std::string      advanced_to_json_cai(const advanced_options& options);
advanced_options advanced_from_json_cai(const std::string& text);

// The start time, as local time at From ("from_lon" turns Zulu into local: 15 degrees an hour).
// "now_local": the computer's local time. Nothing = X-Plane's own time.
std::optional<mission::mission_info::start_time_info> pick_start_time_cai(const advanced_options& options, const flight_plan& plan, double from_lon,
                                                                          const std::tm& now_local, std::uint32_t seed);

// 114: the mission's weather: nothing = X-Plane's own. "current": X-Plane's weather now (for
// "store"; nothing when it could not be read)
std::optional<mission::mission_info::weather_info> pick_mission_weather_cai(const advanced_options& options, std::uint32_t seed,
                                                                             const mx::weather::dataref_values* current);
std::string weather_text_cai(const mission::mission_info::weather_info& weather);

std::optional<double> start_payload_kg_cai(const advanced_options& options, const flight_plan& plan);
std::optional<double> start_fuel_kg_cai(const advanced_options& options, const flight_plan& plan);

std::optional<double> simbrief_kg_cai(const flight_plan& plan, const char* key);
std::optional<double> parse_weight_kg_cai(const std::string& text);
std::string           weight_text_cai(double kg);
std::string           advanced_summary_cai(const advanced_options& options);
std::string           start_time_text_cai(const mission::mission_info::start_time_info& time);

// 114 fix1: the plan's departure text ("2026-12-30T18:55Z"; "18:55" alone = today, Zulu)
struct departure_parts
{
  int year{ 2026 };
  int day_of_year{ 1 };
  int hour{ 0 };
  int minute{ 0 };
};
std::optional<departure_parts> departure_parts_cai(const std::string& text);
std::string                    departure_text_cai(int year, int day_of_year, int hour, int minute);   // "2026-12-30T18:55Z"
std::string                    departure_now_zulu_cai();                                              // the computer's clock, Zulu
std::string                    departure_short_cai(const departure_parts& parts);                     // "30 Dec 18:55Z"
// 114 fix1: the start time line on the Takeoff tab: where the start time comes from
std::string start_time_source_cai(const advanced_options& options, const std::string& departure_z);

} // namespace mx::flightplan
