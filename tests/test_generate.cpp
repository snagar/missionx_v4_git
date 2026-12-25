// =====================================================================================
// tests/test_generate.cpp
// Developer: Snagar.Dev
//
// build 82: the Generate core, part 1: places, sources, picking, recipes, the fallback
// order, the next-leg worker (status, cancel) and the query texts. No X-Plane, no web.
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/db/sqlite_db.hpp"
#include "core/db/xp_data_writer.hpp"
#include "core/generate/leg_target.hpp"
#include "core/generate/next_leg_service.hpp"
#include "core/generate/place.hpp"
#include "core/generate/place_pick.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/query_texts.hpp"
#include "core/generate/recipe.hpp"
#include "core/util/status_board.hpp"

using namespace mx::generate;

namespace
{

// about 0.0167 deg of latitude per nm
place make_place_cai(place_kind kind, std::string id, double lat, double lon)
{
  place made;
  made.kind = kind;
  made.id   = id;
  made.name = id;
  made.lat  = lat;
  made.lon  = lon;
  return made;
}

// a small apt.dat: an airport with a helipad, two heliports, an oil rig, a second airport
const char* k_generate_apt = "I\n1200 test\n\n"
                             "1 30 0 0 AAA1 Home Field\n"
                             "100 30.00 1 0 0.25 0 0 0 09 32.0000 34.9900 0 0 0 0 0 0 27 32.0000 35.0100 0 0 0 0 0 0\n"
                             "102 H1 32.0010 35.0000 0.00 20.00 20.00 1 0 0 0.25 0\n"
                             "\n"
                             "17 100 0 0 HEL1 North Heliport\n"
                             "102 H1 32.2000 35.0000 0.00 20.00 20.00 1 0 0 0.25 0\n"
                             "\n"
                             "17 100 0 0 HEL2 South Heliport\n"
                             "102 H1 31.8000 35.0000 0.00 20.00 20.00 1 0 0 0.25 0\n"
                             "\n"
                             "17 120 0 0 RIG1 Rig Alpha\n"
                             "1302 is_oilrig 1\n"
                             "102 H1 32.0000 34.7000 0.00 20.00 20.00 1 0 0 0.25 0\n"
                             "\n"
                             "1 30 0 0 AAA2 Far Field\n"
                             "100 30.00 1 0 0.25 0 0 0 09 32.6000 34.9900 0 0 0 0 0 0 27 32.6000 35.0100 0 0 0 0 0 0\n"
                             "\n"
                             "99\n";

void build_generate_db_cai(mx::db::database& db)
{
  REQUIRE(db.open_cai(":memory:"));
  mx::db::xp_data_writer writer(db);
  REQUIRE(writer.begin_cai(true));
  REQUIRE(writer.add_apt_dat_text_cai(k_generate_apt, { "gen.dat", "Generate test", false }));
  REQUIRE(writer.finish_cai());
}

std::vector<std::string> ids_cai(const std::vector<place>& places)
{
  std::vector<std::string> ids;
  for (const auto& found : places)
    ids.push_back(found.id);
  std::sort(ids.begin(), ids.end());
  return ids;
}

} // namespace

TEST_CASE("generate: place kinds, query text, bearing gap")
{
  for (const place_kind kind : k_place_kinds)
    CHECK(place_kind_from_key_cai(place_kind_key_cai(kind)) == kind);
  CHECK_FALSE(place_kind_from_key_cai("castle").has_value());
  CHECK(place_id_for_icao_cai("LLBG") == "icao:LLBG");

  CHECK(bearing_gap_deg_cai(10.0, 350.0) == doctest::Approx(20.0));
  CHECK(bearing_gap_deg_cai(90.0, 270.0) == doctest::Approx(180.0));
  CHECK(bearing_gap_deg_cai(0.0, 0.0) == doctest::Approx(0.0));

  place_query query;
  query.kind              = place_kind::heliport;
  query.min_nm            = 5.0;
  query.max_nm            = 40.0;
  query.avoid_bearing_deg = 180.0;
  query.used_ids          = { "icao:AAA1" };
  const std::string text  = describe_query_cai(query);
  CHECK(text.find("heliport 5..40 nm") != std::string::npos);
  CHECK(text.find("not toward 180") != std::string::npos);
  CHECK(text.find("1 used") != std::string::npos);
}

TEST_CASE("generate: query texts are built in, can be replaced, and fill {keys}")
{
  clear_query_text_overrides_cai();
  const std::string servers = query_text_cai(k_text_overpass_servers);
  CHECK(servers.find("overpass-api.de") != std::string::npos);
  CHECK(query_text_cai(k_text_overpass_roads).find("{bbox}") != std::string::npos);
  CHECK(query_text_cai("no_such_text").empty());
  CHECK(query_text_names_cai().size() >= 3);

  set_query_text_override_cai(k_text_overpass_roads, "way({bbox});out;");
  CHECK(query_text_cai(k_text_overpass_roads) == "way({bbox});out;");
  clear_query_text_overrides_cai();
  CHECK(query_text_cai(k_text_overpass_roads) != "way({bbox});out;");

  const text_values values = { { "bbox", "1,2,3,4" }, { "name", "Haifa" } };
  CHECK(fill_text_cai("way({bbox});out; // {name} {other}", values) == "way(1,2,3,4);out; // Haifa {other}");
  CHECK(fill_text_cai("{\"json\": 1} {bbox", values) == "{\"json\": 1} {bbox");
  CHECK(fill_text_cai("", values).empty());
}

TEST_CASE("generate: pick a place: ring, used, direction (soft), same seed same pick")
{
  // from 32.0,35.0: north 12 nm, south 12 nm, east about 10 nm, far north 36 nm
  const std::vector<place> candidates = { make_place_cai(place_kind::heliport, "north", 32.2, 35.0),
                                          make_place_cai(place_kind::heliport, "south", 31.8, 35.0),
                                          make_place_cai(place_kind::heliport, "east", 32.0, 35.2),
                                          make_place_cai(place_kind::heliport, "far", 32.6, 35.0) };
  place_query query;
  query.kind     = place_kind::heliport;
  query.from_lat = 32.0;
  query.from_lon = 35.0;
  query.min_nm   = 5.0;
  query.max_nm   = 20.0;

  std::mt19937 rng(1);
  pick_result  pick = pick_place_cai(candidates, query, rng);
  REQUIRE(pick.chosen.has_value());
  CHECK(pick.candidates == 4);
  CHECK(pick.in_ring == 3);
  CHECK(pick.chosen->id != "far");
  CHECK(pick.chosen->distance_nm == doctest::Approx(12.0).epsilon(0.02));

  // used places are never picked again
  query.used_ids = { "north", "south" };
  pick           = pick_place_cai(candidates, query, rng);
  REQUIRE(pick.chosen.has_value());
  CHECK(pick.chosen->id == "east");
  query.used_ids = { "north", "south", "east" };
  pick           = pick_place_cai(candidates, query, rng);
  CHECK_FALSE(pick.chosen.has_value());
  CHECK(pick.reason.find("used") != std::string::npos);

  // not back toward the south: north or east
  query.used_ids.clear();
  query.avoid_bearing_deg = 180.0;
  for (int round = 0; round < 20; ++round)
  {
    pick = pick_place_cai(candidates, query, rng);
    REQUIRE(pick.chosen.has_value());
    CHECK(pick.chosen->id != "south");
  }
  // the direction rule is dropped when it leaves nothing
  query.used_ids = { "north", "east" };
  pick           = pick_place_cai(candidates, query, rng);
  REQUIRE(pick.chosen.has_value());
  CHECK(pick.chosen->id == "south");
  CHECK(pick.avoid_ignored);
  CHECK(describe_pick_cai(pick).find("direction rule dropped") != std::string::npos);

  // the same seed gives the same pick, whatever order the source returned
  query.used_ids.clear();
  query.avoid_bearing_deg.reset();
  std::vector<place> reversed(candidates.rbegin(), candidates.rend());
  std::mt19937       first_rng(42);
  std::mt19937       second_rng(42);
  CHECK(pick_place_cai(candidates, query, first_rng).chosen->id == pick_place_cai(reversed, query, second_rng).chosen->id);

  // nothing in the ring
  query.min_nm = 50.0;
  query.max_nm = 60.0;
  pick         = pick_place_cai(candidates, query, rng);
  CHECK_FALSE(pick.chosen.has_value());
  CHECK(pick.reason == "none in 50..60 nm");
}

TEST_CASE("generate: recipes: medevac and cargo legs")
{
  const recipe medevac = medevac_recipe_cai();
  CHECK(medevac.plane == mx::db::plane_category::helos);
  CHECK(medevac.default_legs == 3);
  CHECK(medevac.step_for_leg_cai(0, 3).role == leg_role::pickup);
  CHECK(medevac.step_for_leg_cai(0, 3).avoid_back);
  CHECK(medevac.step_for_leg_cai(1, 3).role == leg_role::hospital);
  CHECK(medevac.step_for_leg_cai(1, 3).order.front().kind == place_kind::hospital);
  CHECK(medevac.step_for_leg_cai(2, 3).role == leg_role::return_home);
  CHECK(medevac.step_for_leg_cai(2, 4).role == leg_role::pickup);
  CHECK(medevac.step_for_leg_cai(3, 4).role == leg_role::hospital);   // an even count ends at the hospital

  const recipe cargo = cargo_recipe_cai();
  CHECK_FALSE(cargo.plane.has_value());
  const leg_step delivery = cargo.step_for_leg_cai(0, 3);
  CHECK(delivery.role == leg_role::delivery);
  REQUIRE(delivery.order.size() == 3);
  CHECK(delivery.order[1].ring_scale == doctest::Approx(k_wider_ring_scale));
  CHECK(delivery.order.back().kind == place_kind::start_point);

  CHECK(mission_type_from_key_cai(mission_type_key_cai(mission_type::medevac)) == mission_type::medevac);
  CHECK(recipe_for_cai(mission_type::cargo).title == "Cargo");
}

TEST_CASE("generate: the X-Plane database as a place source")
{
  mx::db::database db;
  build_generate_db_cai(db);
  db_place_source_cai source(&db);
  CHECK(source.serves_cai(place_kind::heliport));
  CHECK_FALSE(source.serves_cai(place_kind::hospital));

  place_query query;
  query.from_lat = 32.0;
  query.from_lon = 35.0;
  query.min_nm   = 0.0;
  query.max_nm   = 50.0;

  query.kind               = place_kind::heliport;
  source_result heliports  = source.find_cai(query, {});
  CHECK(heliports.error.empty());
  CHECK(ids_cai(heliports.places) == std::vector<std::string>{ "icao:HEL1", "icao:HEL2" });
  CHECK(heliports.asked.find("kind heliport") != std::string::npos);

  query.kind = place_kind::oil_rig;
  CHECK(ids_cai(source.find_cai(query, {}).places) == std::vector<std::string>{ "icao:RIG1" });
  query.kind = place_kind::helipad;
  CHECK(ids_cai(source.find_cai(query, {}).places) == std::vector<std::string>{ "icao:AAA1" });
  query.kind = place_kind::airport;
  CHECK(ids_cai(source.find_cai(query, {}).places) == std::vector<std::string>{ "icao:AAA1", "icao:AAA2" });
  query.min_nm = 20.0;
  CHECK(ids_cai(source.find_cai(query, {}).places) == std::vector<std::string>{ "icao:AAA2" });

  // a cancel before the work: nothing done
  const source_result stopped = source.find_cai(query, []() { return true; });
  CHECK(stopped.cancelled);
  CHECK(stopped.places.empty());

  // a file that is not there
  db_place_source_cai missing(std::filesystem::path("no_such_folder/no_such.db"));
  CHECK_FALSE(missing.find_cai(query, {}).error.empty());
}

TEST_CASE("generate: the leg's target follows the fallback order")
{
  auto heliports = std::make_shared<fixed_place_source_cai>(
    "heliports", std::vector<place>{ make_place_cai(place_kind::heliport, "hel_north", 32.2, 35.0) });
  const place_sources sources = { heliports };

  build_state state;
  state.lat        = 32.0;
  state.lon        = 35.0;
  state.start_lat  = 31.9;
  state.start_lon  = 35.0;
  state.start_name = "Home base";
  state.leg_index  = 1;
  state.leg_count  = 3;

  // medevac hospital: no hospital source yet -> the heliport
  const leg_step hospital = medevac_recipe_cai().step_for_leg_cai(1, 3);
  std::mt19937   rng(5);
  std::vector<std::string> stages;
  target_result  found = find_leg_target_cai(hospital, state, sources, rng, [&](const std::string& stage) { stages.push_back(stage); }, {});
  REQUIRE(found.target.has_value());
  CHECK(found.target->id == "hel_north");
  CHECK(found.tries.front().find("no source") != std::string::npos);
  REQUIRE_FALSE(stages.empty());
  CHECK(stages.front().find("Heliport") != std::string::npos);
  CHECK(found.summary.find("heliport") != std::string::npos);

  // the heliport already used -> helipad, airport: none -> back to start
  state.used_ids = { "hel_north" };
  found          = find_leg_target_cai(hospital, state, sources, rng, {}, {});
  REQUIRE(found.target.has_value());
  CHECK(found.target->kind == place_kind::start_point);
  CHECK(found.target->name == "Home base");
  CHECK(found.target->distance_nm == doctest::Approx(6.0).epsilon(0.02));

  // a medevac pick up has no "back to start": nothing found
  const leg_step pickup = medevac_recipe_cai().step_for_leg_cai(0, 3);
  found                 = find_leg_target_cai(pickup, state, sources, rng, {}, {});
  CHECK_FALSE(found.target.has_value());
  CHECK(found.summary.find("nothing found") != std::string::npos);

  // the wider ring: cargo finds the far airport on its second try
  auto airports = std::make_shared<fixed_place_source_cai>(
    "airports", std::vector<place>{ make_place_cai(place_kind::airport, "far_field", 32.0 + 200.0 / 60.0, 35.0) });
  const leg_step delivery = cargo_recipe_cai().step_for_leg_cai(0, 3);
  state.used_ids.clear();
  found = find_leg_target_cai(delivery, state, { airports }, rng, {}, {});
  REQUIRE(found.target.has_value());
  CHECK(found.target->id == "far_field");
  CHECK(airports->calls_cai() == 2);

  // cancelled before it starts
  found = find_leg_target_cai(delivery, state, { airports }, rng, {}, []() { return true; });
  CHECK(found.cancelled);
  CHECK_FALSE(found.target.has_value());
}

TEST_CASE("generate: when to build the next leg")
{
  // prefetch: 5 nm before the target, or half the leg when it is shorter
  CHECK_FALSE(should_build_next_leg_cai(next_leg_mode::prefetch, 20.0, 40.0, false));
  CHECK(should_build_next_leg_cai(next_leg_mode::prefetch, 5.0, 40.0, false));
  CHECK_FALSE(should_build_next_leg_cai(next_leg_mode::prefetch, 4.0, 6.0, false));
  CHECK(should_build_next_leg_cai(next_leg_mode::prefetch, 3.0, 6.0, false));
  CHECK(should_build_next_leg_cai(next_leg_mode::prefetch, 30.0, 40.0, true));
  // after_done: only once the leg is done
  CHECK_FALSE(should_build_next_leg_cai(next_leg_mode::after_done, 0.1, 40.0, false));
  CHECK(should_build_next_leg_cai(next_leg_mode::after_done, 0.1, 40.0, true));
  CHECK(next_leg_mode_from_key_cai(next_leg_mode_key_cai(next_leg_mode::after_done)) == next_leg_mode::after_done);
  CHECK_FALSE(next_leg_mode_from_key_cai("soon").has_value());
}

TEST_CASE("generate: the next-leg worker: result, status bar, cancel")
{
  mx::util::status_board_cai board;
  auto heliports = std::make_shared<fixed_place_source_cai>(
    "heliports", std::vector<place>{ make_place_cai(place_kind::heliport, "hel_north", 32.2, 35.0) });
  next_leg_service_cai service({ heliports }, board);
  CHECK(service.state_cai() == next_leg_state::idle);
  CHECK_FALSE(service.take_result_cai().has_value());

  next_leg_request request;
  request.step            = medevac_recipe_cai().step_for_leg_cai(1, 3);
  request.state.lat       = 32.0;
  request.state.lon       = 35.0;
  request.state.leg_index = 1;
  request.state.leg_count = 3;
  request.seed            = 9;

  REQUIRE(service.start_cai(request));
  REQUIRE(service.wait_cai(5.0));
  CHECK(service.state_cai() == next_leg_state::ready);
  CHECK_FALSE(service.start_cai(request));   // the result was not taken yet
  auto result = service.take_result_cai();
  REQUIRE(result.has_value());
  REQUIRE(result->target.has_value());
  CHECK(result->target->id == "hel_north");
  CHECK(service.state_cai() == next_leg_state::idle);
  bool posted = false;
  for (const auto& message : board.history_cai())
    if (message.text.find("Leg 2: ") != std::string::npos)
      posted = true;
  CHECK(posted);
  CHECK_FALSE(board.view_cai().job.has_value());

  // Cancel on the status bar ends a slow job
  heliports->set_delay_ms_cai(5000);
  REQUIRE(service.start_cai(request));
  for (int round = 0; round < 200 && !board.view_cai().job; ++round)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  const auto job = board.view_cai().job;
  REQUIRE(job.has_value());
  CHECK(job->can_cancel);
  CHECK(job->task == "Building leg 2 of 3");
  board.cancel_job_cai(job->id);
  REQUIRE(service.wait_cai(2.0));
  CHECK(service.state_cai() == next_leg_state::cancelled);
  result = service.take_result_cai();
  REQUIRE(result.has_value());
  CHECK(result->cancelled);

  // the service's own cancel; and nothing found -> failed
  REQUIRE(service.start_cai(request));
  service.cancel_cai();
  REQUIRE(service.wait_cai(2.0));
  CHECK(service.state_cai() == next_leg_state::cancelled);
  service.take_result_cai();

  heliports->set_delay_ms_cai(0);
  request.step = medevac_recipe_cai().step_for_leg_cai(0, 3);   // a pick up: no "back to start"
  request.state.used_ids = { "hel_north" };
  REQUIRE(service.start_cai(request));
  REQUIRE(service.wait_cai(5.0));
  CHECK(service.state_cai() == next_leg_state::failed);
  service.take_result_cai();

  // a job still running when the service goes away is stopped and joined
  heliports->set_delay_ms_cai(5000);
  request.step = medevac_recipe_cai().step_for_leg_cai(1, 3);
  request.state.used_ids.clear();
  REQUIRE(service.start_cai(request));
}
