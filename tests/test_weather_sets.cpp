// =====================================================================================
// tests/test_weather_sets.cpp
// Developer: Snagar.Dev
//
// Role: build 114: the mission weather (v3's sets): picking, the Advanced settings' JSON, the
//       mission file, and the start setup (the fake sim). Invented X-Plane values only.
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>

#include "core/flightplan/plan_advanced.hpp"
#include "core/mission/io/json_read.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/weather/weather_sets.hpp"

namespace fp = mx::flightplan;
namespace wx = mx::weather;

TEST_CASE("weather sets: nine sets, each with the same datarefs (114)")
{
  const auto& sets = wx::weather_sets_cai();
  REQUIRE(sets.size() == static_cast<std::size_t>(wx::k_weather_set_count));
  const auto names = wx::weather_dataref_names_cai();
  CHECK(names.size() == 16);
  for (const auto& set : sets)
  {
    REQUIRE(set.values.size() == names.size());
    for (const auto& name : names)   // the same datarefs (v3's order differs in the first set)
      CHECK(std::any_of(set.values.begin(), set.values.end(), [&name](const auto& value) { return value.first == name; }));
  }
  CHECK(std::string(sets[0].name) == "Clear");
  CHECK(std::string(sets[8].name) == "Stormy");
}

TEST_CASE("weather: a pick stays in the chosen sets and change modes (114)")
{
  const std::uint16_t sets  = (1u << 2) | (1u << 6);
  const std::uint8_t  modes = (1u << 1) | (1u << 5);
  bool seen_2 = false, seen_6 = false;
  for (std::uint32_t seed = 0; seed < 64; ++seed)
  {
    const auto picked = wx::pick_weather_cai(sets, modes, seed);
    CHECK((picked.name == "Scattered" || picked.name == "Foggy"));
    CHECK((picked.change_mode == 1 || picked.change_mode == 5));
    seen_2 |= picked.name == "Scattered";
    seen_6 |= picked.name == "Foggy";
  }
  CHECK(seen_2);
  CHECK(seen_6);
  // nothing chosen: any set; the default change mode is static
  fp::advanced_options options;
  CHECK(options.change_modes == wx::k_default_change_modes);
  options.weather = wx::weather_choice::predefined;
  const auto weather = fp::pick_mission_weather_cai(options, 7u, nullptr);
  REQUIRE(weather);
  CHECK(weather->change_mode == wx::k_change_mode_static);
  CHECK(fp::weather_text_cai(*weather).find("(Static)") != std::string::npos);
}

TEST_CASE("weather: X-Plane's own, and saving X-Plane's (114)")
{
  fp::advanced_options options;
  CHECK_FALSE(fp::pick_mission_weather_cai(options, 1u, nullptr));
  options.weather = wx::weather_choice::store;
  CHECK_FALSE(fp::pick_mission_weather_cai(options, 1u, nullptr));   // could not be read
  const wx::dataref_values now = { { "sim/weather/region/rain_percent", "0.5" } };   // invented
  const auto kept = fp::pick_mission_weather_cai(options, 1u, &now);
  REQUIRE(kept);
  CHECK(kept->values == now);
  CHECK(kept->change_mode == wx::k_change_mode_static);
}

TEST_CASE("weather: the Advanced settings keep the choice (114)")
{
  fp::advanced_options options;
  options.weather      = wx::weather_choice::predefined;
  options.weather_sets = 0x1F0;
  options.change_modes = 0x41;
  const auto again = fp::advanced_from_json_cai(fp::advanced_to_json_cai(options));
  CHECK(again.weather == wx::weather_choice::predefined);
  CHECK(again.weather_sets == 0x1F0);
  CHECK(again.change_modes == 0x41);
  // older settings: X-Plane's own, static
  const auto old = fp::advanced_from_json_cai(R"({"time":0})");
  CHECK(old.weather == wx::weather_choice::xplane);
  CHECK(old.change_modes == wx::k_default_change_modes);
  CHECK(fp::advanced_summary_cai(again).find("Weather: a weather set") != std::string::npos);
}

// 116 fix3: the internet METAR is opt-in: an older settings file (the old default, on) turns it
// off once; a pilot's choice after that is kept
#include <filesystem>
#include <fstream>

#include "core/settings/settings.hpp"

TEST_CASE("settings: the internet METAR is opt-in (116 fix3)")
{
  const auto file = std::filesystem::temp_directory_path() / "mx_test_metar_opt_in.json";
  {
    std::ofstream out(file);
    out << R"({ "metar_internet": true })";
  }
  mx::settings::settings_data old_file;
  std::string                 error;
  REQUIRE(old_file.load_cai(file, error));
  CHECK_FALSE(old_file.metar_internet);
  {
    std::ofstream out(file);
    out << R"({ "metar_internet": true, "metar_opt_in": true })";
  }
  mx::settings::settings_data chosen;
  REQUIRE(chosen.load_cai(file, error));
  CHECK(chosen.metar_internet);
  mx::settings::settings_data fresh;
  CHECK_FALSE(fresh.metar_internet);
  std::error_code ec;
  std::filesystem::remove(file, ec);
}
