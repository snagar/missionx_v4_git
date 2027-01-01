#pragma once
// =====================================================================================
// src/core/weather/weather_sets.hpp
// Developer: Snagar.Dev
//
// Role: build 114: the mission's weather (as v3):
//   - the 9 predefined X-Plane 12 sets (v3's values) and the change modes;
//   - the choice in the Advanced settings, resolved at Build/Generate: one random set from
//     the ones picked and one random change mode; or X-Plane's current weather, read and kept;
//   - text helpers: a dataref's value is kept as text ("1.,2.,3." for an array).
// =====================================================================================

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mx::weather
{

using dataref_values = std::vector<std::pair<std::string, std::string>>;   // dataref name, value text

struct weather_set
{
  const char*    name;
  dataref_values values;
};

// the 9 sets, v3's order (bit n of a "sets" mask = set n)
const std::vector<weather_set>& weather_sets_cai();
inline constexpr int k_weather_set_count = 9;

// X-Plane 12's sim/weather/region/change_mode (7 = real weather: not offered)
inline constexpr int k_change_mode_count   = 7;
inline constexpr int k_change_mode_static  = 3;
inline constexpr const char* k_change_mode_names[k_change_mode_count] = { "Rapidly improving", "Improving", "Gradually improving", "Static",
                                                                          "Gradually deteriorating", "Deteriorating", "Rapidly deteriorating" };
inline constexpr const char* k_change_mode_dataref  = "sim/weather/region/change_mode";
inline constexpr const char* k_update_now_dataref   = "sim/weather/region/update_immediately";

// the datarefs "save X-Plane's weather" reads (the sets' own list)
std::vector<std::string> weather_dataref_names_cai();

// the weather kept in a mission
struct mission_weather
{
  std::string    name;                              // a set's name, or "Saved from X-Plane"
  int            change_mode{ k_change_mode_static };
  dataref_values values;
};

enum class weather_choice : int
{
  xplane     = 0,   // X-Plane's own, not changed
  store      = 1,   // X-Plane's weather when the mission is built, kept with it
  predefined = 2,   // one of the picked sets
};

// the picked set and change mode for a "predefined" choice ("sets"/"modes": bit masks; 0 = any)
mission_weather pick_weather_cai(std::uint16_t sets, std::uint8_t modes, std::uint32_t seed);

inline constexpr std::uint8_t k_default_change_modes = static_cast<std::uint8_t>(1u << k_change_mode_static);

} // namespace mx::weather
