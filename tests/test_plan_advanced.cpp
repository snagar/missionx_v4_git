// =====================================================================================
// tests/test_plan_advanced.cpp
// Developer: Snagar.Dev
//
// Role: build 109: the Advanced settings of Build a mission (the start time, the weights).
//       All the numbers are invented.
// =====================================================================================

#include <doctest/doctest.h>

#include "core/flightplan/plan_advanced.hpp"

namespace fp = mx::flightplan;

TEST_CASE("plan advanced: off by default; the JSON keeps every choice")
{
  const fp::advanced_options none;
  fp::flight_plan            plan;
  std::tm                    now{};
  CHECK_FALSE(fp::pick_start_time_cai(none, plan, 0.0, now, 1).has_value());
  CHECK_FALSE(fp::start_payload_kg_cai(none, plan).has_value());
  CHECK_FALSE(fp::start_fuel_kg_cai(none, plan).has_value());
  CHECK(fp::advanced_summary_cai(none).find("Time: X-Plane's own") == 0);

  fp::advanced_options options;
  options.time       = fp::time_choice::preferred;
  options.months     = 0x0005;
  options.parts      = static_cast<std::uint8_t>(fp::day_part_bit_cai(fp::day_part::evening) | fp::day_part_bit_cai(fp::day_part::night));
  options.weight_on  = true;
  options.crew       = 3;
  options.payload_kg = 42.5;
  const auto back    = fp::advanced_from_json_cai(fp::advanced_to_json_cai(options));
  CHECK(back.time == fp::time_choice::preferred);
  CHECK(back.months == 0x0005);
  CHECK(back.parts == 0x0C);   // 111: evening and night
  // older settings: one part (3 = evening); any time without the night
  CHECK(fp::advanced_from_json_cai(R"({"time": 5, "part": 3})").parts == fp::day_part_bit_cai(fp::day_part::evening));
  CHECK(fp::advanced_from_json_cai(R"({"time": 3, "night_too": false})").parts == 0x07);
  CHECK(back.crew == 3);
  CHECK(back.payload_kg == doctest::Approx(42.5));
  // bad text: the defaults
  CHECK(fp::advanced_from_json_cai("not json").time == fp::time_choice::xplane);
  CHECK(fp::advanced_from_json_cai(R"({"time": 99, "crew": -4})").crew == 0);
}

TEST_CASE("plan advanced: the start time choices")
{
  fp::flight_plan plan;
  plan.departure_z = "2026-06-21T22:35Z";
  std::tm now{};
  now.tm_yday = 9;   // 10 January
  now.tm_hour = 14;
  now.tm_min  = 7;

  fp::advanced_options options;
  options.time = fp::time_choice::plan_departure;
  // 111 fix3: kept as Zulu (no time-zone guess)
  auto time = fp::pick_start_time_cai(options, plan, -120.0, now, 1);
  REQUIRE(time.has_value());
  CHECK(time->day_of_year == 172);
  CHECK(time->hour == 22);
  CHECK(time->minute == 35);
  CHECK(time->zulu.value_or(false));
  CHECK(fp::start_time_text_cai(*time) == "21 Jun, 22:35 (Zulu)");
  // no departure: X-Plane's own
  plan.departure_z.clear();
  CHECK_FALSE(fp::pick_start_time_cai(options, plan, 0.0, now, 1).has_value());

  options.time = fp::time_choice::computer;
  time         = fp::pick_start_time_cai(options, plan, 0.0, now, 1);
  REQUIRE(time.has_value());
  CHECK(time->day_of_year == 10);
  CHECK(time->hour == 14);
  CHECK(time->minute == 7);

  // 111: any time in the morning or at night only: never 12:00 to 20:59
  options.time  = fp::time_choice::any_time;
  options.parts = static_cast<std::uint8_t>(fp::day_part_bit_cai(fp::day_part::morning) | fp::day_part_bit_cai(fp::day_part::night));
  bool saw_morning = false;
  bool saw_night   = false;
  for (std::uint32_t seed = 1; seed < 200; ++seed)
  {
    time = fp::pick_start_time_cai(options, plan, 0.0, now, seed);
    REQUIRE(time.has_value());
    const bool morning = time->hour >= 6 && time->hour < 12;
    const bool night   = time->hour >= 21 || time->hour < 6;
    CHECK((morning || night));
    saw_morning |= morning;
    saw_night |= night;
    CHECK(time->minute % 5 == 0);
  }
  CHECK(saw_morning);
  CHECK(saw_night);

  options.time   = fp::time_choice::preferred;   // March only, the morning
  options.months = 1u << 2;
  options.parts  = fp::day_part_bit_cai(fp::day_part::morning);
  for (std::uint32_t seed = 1; seed < 60; ++seed)
  {
    time = fp::pick_start_time_cai(options, plan, 0.0, now, seed);
    REQUIRE(time.has_value());
    CHECK(time->day_of_year >= 60);   // 1 March
    CHECK(time->day_of_year <= 90);   // 31 March
    CHECK(time->hour >= 6);
    CHECK(time->hour <= 11);
  }

  options.time              = fp::time_choice::exact;
  options.exact_day_of_year = 1;
  options.exact_hour        = 23;
  options.exact_minute      = 55;
  time                      = fp::pick_start_time_cai(options, plan, 0.0, now, 1);
  REQUIRE(time.has_value());
  CHECK(fp::start_time_text_cai(*time) == "1 Jan, 23:55 (local)");
}

TEST_CASE("plan advanced: the payload and the fuel")
{
  fp::flight_plan plan;
  plan.simbrief = { { "units", "lbs" }, { "payload", "2204.6226" }, { "block_fuel", "4409.2452" } };   // invented
  fp::advanced_options options;
  options.weight_on = true;   // one crew of 85 kg
  CHECK(fp::start_payload_kg_cai(options, plan).value_or(0.0) == doctest::Approx(85.0));
  CHECK_FALSE(fp::start_fuel_kg_cai(options, plan).has_value());   // SimBrief fuel not chosen
  options.simbrief_payload = true;
  options.simbrief_fuel    = true;
  CHECK(fp::start_payload_kg_cai(options, plan).value_or(0.0) == doctest::Approx(1085.0));   // lb turned into kg, the crew added
  CHECK(fp::start_fuel_kg_cai(options, plan).value_or(0.0) == doctest::Approx(2000.0));
  // no SimBrief payload: your own
  plan.simbrief            = nlohmann::json::object();
  options.own_payload      = true;
  options.payload_kg       = 50.0;
  options.crew             = 2;
  CHECK(fp::start_payload_kg_cai(options, plan).value_or(0.0) == doctest::Approx(220.0));
  CHECK_FALSE(fp::start_fuel_kg_cai(options, plan).has_value());
  // 110: your fuel (no SimBrief plan, as on Generate)
  options.simbrief_fuel = false;
  options.own_fuel      = true;
  options.fuel_kg       = 180.0;
  CHECK(fp::start_fuel_kg_cai(options, plan).value_or(0.0) == doctest::Approx(180.0));
  CHECK(fp::advanced_summary_cai(options).find("your fuel") != std::string::npos);
  CHECK(fp::advanced_from_json_cai(fp::advanced_to_json_cai(options)).own_fuel);

  // typed weights: kg or lb
  CHECK(fp::parse_weight_kg_cai("85").value_or(0.0) == doctest::Approx(85.0));
  CHECK(fp::parse_weight_kg_cai("85 kg").value_or(0.0) == doctest::Approx(85.0));
  CHECK(fp::parse_weight_kg_cai("187.39 lb").value_or(0.0) == doctest::Approx(85.0).epsilon(0.001));
  CHECK(fp::parse_weight_kg_cai("187LBS").has_value());
  CHECK_FALSE(fp::parse_weight_kg_cai("heavy").has_value());
  CHECK_FALSE(fp::parse_weight_kg_cai("85 stone").has_value());
  CHECK_FALSE(fp::parse_weight_kg_cai("-3").has_value());
  CHECK(fp::weight_text_cai(85.0) == "85 kg (187 lb)");
}

// 114 fix1: the plan's departure text, and where the start time comes from
TEST_CASE("plan advanced: the departure text and the start line (114 fix1)")
{
  const auto full = fp::departure_parts_cai("2026-12-20T20:55Z");
  REQUIRE(full);
  CHECK(full->year == 2026);
  CHECK(full->day_of_year == 354);
  CHECK(full->hour == 20);
  CHECK(full->minute == 55);
  CHECK(fp::departure_text_cai(2026, 354, 20, 55) == "2026-12-20T20:55Z");
  CHECK(fp::departure_short_cai(*full) == "20 Dec 20:55Z");
  const auto alone = fp::departure_parts_cai("08:00");   // older plans: the time alone = today
  REQUIRE(alone);
  CHECK(alone->hour == 8);
  CHECK_FALSE(fp::departure_parts_cai("08"));
  CHECK_FALSE(fp::departure_parts_cai("25:00"));
  CHECK(fp::departure_parts_cai(fp::departure_now_zulu_cai()).has_value());

  fp::advanced_options options;
  options.time = fp::time_choice::plan_departure;
  CHECK(fp::start_time_source_cai(options, "2026-12-20T20:55Z") == "Mission start time: 20 Dec 20:55Z (the plan's departure time)");
  CHECK(fp::start_time_source_cai(options, "").find("no departure") != std::string::npos);
  options.time = fp::time_choice::preferred;
  CHECK(fp::start_time_source_cai(options, "").find("preferred months") != std::string::npos);
}
