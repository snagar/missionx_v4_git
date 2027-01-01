// =====================================================================================
// tests/test_simbrief.cpp
// Developer: Snagar.Dev
//
// Build 107: SimBrief's answer -> our flight plan, with an invented answer (made up airports,
// route and ids: never a real pilot's file). The Pilot ID check, the address, the fields, an
// alternate given as a list, no alternate, an error answer, not JSON, and no ids in the plan.
// =====================================================================================

#include <doctest/doctest.h>

#include "core/flightplan/simbrief.hpp"

namespace fp = mx::flightplan;

namespace
{

// the shape of SimBrief's JSON (values as text, "{}" for empty), invented values
const char* k_answer = R"({
  "fetch": { "userid": "123456", "static_id": {}, "status": "Success", "time": "0.01" },
  "params": { "request_id": "999", "user_id": "123456", "time_generated": "1798150527", "airac": "2613", "units": "kgs" },
  "general": { "icao_airline": "XAL", "flight_number": "77", "route": "ALPHA1 FIXAA Q1 FIXBB DCT VORC", "initial_altitude": "35000", "costindex": "40" },
  "origin": { "icao_code": "XAAA", "plan_rwy": "28L", "name": "ALPHA FIELD" },
  "destination": { "icao_code": "XBBB", "plan_rwy": "21", "name": "BRAVO FIELD" },
  "alternate": { "icao_code": "XCCC", "plan_rwy": "35" },
  "navlog": { "fix": [ { "ident": "FIXAA", "wind_dir": "200", "wind_spd": "20" },
                       { "ident": "TOC", "wind_dir": "237", "wind_spd": "81", "oat": "-50", "oat_isa_dev": "7", "altitude_feet": "35000", "via_airway": "Q1" } ] },
  "aircraft": { "icaocode": "B738", "name": "B737-800", "reg": "N12345" },
  "fuel": { "plan_ramp": "7332", "enroute_burn": "4341", "reserve": "988" },
  "weights": { "payload": "13249", "est_tow": "62036" },
  "times": { "sched_out": "1797800100" },
  "weather": { "orig_metar": "XAAA 010000Z 27010KT CAVOK 10/05 Q1013", "dest_metar": "XBBB 010000Z 00000KT CAVOK 12/06 Q1015", "altn_metar": {} }
})";

} // namespace

TEST_CASE("simbrief: the Pilot ID and the address (107)")
{
  CHECK(fp::simbrief_pilot_id_ok_cai("123456"));
  CHECK_FALSE(fp::simbrief_pilot_id_ok_cai(""));
  CHECK_FALSE(fp::simbrief_pilot_id_ok_cai("12a456"));
  CHECK_FALSE(fp::simbrief_pilot_id_ok_cai("1234567890123"));   // longer than 12
  CHECK(fp::simbrief_url_cai("42") == "https://www.simbrief.com/api/xml.fetcher.php?userid=42&json=1");
}

TEST_CASE("simbrief: an answer becomes a plan (107)")
{
  const auto result = fp::read_simbrief_cai(k_answer);
  REQUIRE(result.plan.has_value());
  CHECK(result.error.empty());
  const auto& plan = *result.plan;
  CHECK(plan.source == std::string(fp::k_source_simbrief));
  CHECK(plan.from.icao == "XAAA");
  CHECK(plan.from.runway == "28L");
  CHECK(plan.to.icao == "XBBB");
  CHECK(plan.to.runway == "21");
  CHECK(plan.alternate.icao == "XCCC");
  CHECK(plan.alternate.runway == "35");
  CHECK(plan.route == "ALPHA1 FIXAA Q1 FIXBB DCT VORC");
  CHECK(plan.cruise_ft == 35000);
  CHECK(plan.departure_z == "2026-12-20T20:55Z");   // 1797800100 = 20:55 UTC (114 fix1: with the date)
  CHECK(plan.airac == "2613");
  const auto& sb = plan.simbrief;
  CHECK(sb.value(fp::k_sb_flight, "") == "XAL77");
  CHECK(sb.value(fp::k_sb_aircraft, "") == "B738 B737-800");
  CHECK(sb.value(fp::k_sb_aircraft_icao, "") == "B738");   // 114 fix2
  CHECK(sb.value(fp::k_sb_registration, "") == "N12345");
  CHECK(sb.value(fp::k_sb_cost_index, "") == "40");
  CHECK(sb.value(fp::k_sb_units, "") == "kgs");
  CHECK(sb.value(fp::k_sb_block_fuel, "") == "7332");
  CHECK(sb.value(fp::k_sb_trip_fuel, "") == "4341");
  CHECK(sb.value(fp::k_sb_reserve_fuel, "") == "988");
  CHECK(sb.value(fp::k_sb_payload, "") == "13249");
  CHECK(sb.value(fp::k_sb_takeoff_wt, "") == "62036");
  CHECK(sb.value(fp::k_sb_toc_wind, "") == "237/81");
  CHECK(sb.value(fp::k_sb_toc_oat, "") == "-50");
  CHECK(sb.value(fp::k_sb_toc_isa_dev, "") == "7");
  CHECK(sb.value(fp::k_sb_metar_from, "").find("XAAA") == 0);
  CHECK(sb.value(fp::k_sb_metar_alt, "x").empty());   // "{}": none
  // no ids are kept
  const std::string kept = sb.dump();
  CHECK(kept.find("123456") == std::string::npos);
  CHECK(kept.find("999") == std::string::npos);
}

TEST_CASE("simbrief: alternate as a list, no alternate, errors (107)")
{
  std::string listed = k_answer;
  const std::string one = R"("alternate": { "icao_code": "XCCC", "plan_rwy": "35" })";
  listed.replace(listed.find(one), one.size(), R"("alternate": [ { "icao_code": "XDDD", "plan_rwy": "18" }, { "icao_code": "XEEE" } ])");
  const auto first = fp::read_simbrief_cai(listed);
  REQUIRE(first.plan.has_value());
  CHECK(first.plan->alternate.icao == "XDDD");

  std::string none = k_answer;
  none.replace(none.find(one), one.size(), R"("alternate": {})");
  const auto no_alternate = fp::read_simbrief_cai(none);
  REQUIRE(no_alternate.plan.has_value());
  CHECK(no_alternate.plan->alternate.icao.empty());

  const auto error = fp::read_simbrief_cai(R"({ "fetch": { "status": "Error: Unknown UserID" } })");
  CHECK_FALSE(error.plan.has_value());
  CHECK(error.error == "SimBrief: Error: Unknown UserID");

  CHECK_FALSE(fp::read_simbrief_cai("<html>not json</html>").plan.has_value());
  CHECK_FALSE(fp::read_simbrief_cai(R"({ "fetch": { "status": "Success" }, "origin": {}, "destination": {} })").plan.has_value());
}

// 108 fix2: the Cruise notes (as v3, with the cost index) and weights in kg and lb
TEST_CASE("simbrief: the Cruise notes and both weight units (108 fix2)")
{
  const auto result = fp::read_simbrief_cai(k_answer);
  REQUIRE(result.plan.has_value());
  const std::string notes = fp::simbrief_cruise_notes_cai(result.plan->simbrief);
  CHECK(notes == "TOC: FL350, wind 237/81, OAT -50 \xC2\xB0" "C, ISA +7, airway Q1\nCost index: 40");
  CHECK(fp::simbrief_cruise_notes_cai(nlohmann::json::object()).empty());
  CHECK(fp::simbrief_weight_text_cai("2298", "kgs") == "2298 kg (5066 lb)");
  CHECK(fp::simbrief_weight_text_cai("5066", "lbs") == "5066 lb (2298 kg)");
  CHECK(fp::simbrief_weight_text_cai("12.5", "kgs") == "12.5");   // not a whole number: as it is
}

// 114 fix2: SimBrief's plane, to show next to X-Plane's
TEST_CASE("simbrief: the plan's plane and X-Plane's plane type (114 fix2)")
{
  nlohmann::json sb = { { fp::k_sb_aircraft, "FA8X FALCON 8X" }, { fp::k_sb_aircraft_icao, "FA8X" } };
  auto           plane = fp::simbrief_aircraft_cai(sb);
  CHECK(plane.icao == "FA8X");
  CHECK(plane.text == "FA8X FALCON 8X");
  sb.erase(fp::k_sb_aircraft_icao);   // an older plan: the first word
  CHECK(fp::simbrief_aircraft_cai(sb).icao == "FA8X");
  CHECK(fp::simbrief_aircraft_cai(nlohmann::json::object()).text.empty());
  CHECK(fp::simbrief_aircraft_cai(nlohmann::json{ { fp::k_sb_aircraft, " " } }).icao.empty());
  CHECK(fp::icao_in_plane_name_cai("Cessna Citation X (C750)") == "C750");
  CHECK(fp::icao_in_plane_name_cai("Cessna Skyhawk (G1000) (C172)") == "C172");
  CHECK(fp::icao_in_plane_name_cai("Test plane").empty());
}
