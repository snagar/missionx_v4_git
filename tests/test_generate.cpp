// =====================================================================================
// tests/test_generate.cpp
// Developer: Snagar.Dev
//
// build 82: the Generate core, part 1: places, sources, picking, recipes, the fallback
// order, the next-leg worker (status, cancel) and the query texts. No X-Plane, no web.
// =====================================================================================

#include <doctest/doctest.h>
#include <fmt/format.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/db/sqlite_db.hpp"
#include "core/db/xp_data_writer.hpp"
#include "core/engine/geo.hpp"
#include "core/generate/generated_session.hpp"
#include "core/generate/leg_builder.hpp"
#include "core/engine/runner.hpp"
#include "core/engine/flight_session.hpp"
#include "core/engine/checkpoint.hpp"
#include "core/mission/io/paths.hpp"
#include "core/util/utf8_path.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/generate/leg_target.hpp"
#include "core/generate/next_leg_service.hpp"
#include "core/generate/osm_db_source.hpp"
#include "core/generate/overpass_source.hpp"
#include "core/generate/overpass_servers.hpp"
#include "core/mission/defaults.hpp"
#include "core/generate/place.hpp"
#include "core/generate/place_pick.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/point_checks.hpp"
#include "core/generate/query_texts.hpp"
#include "core/generate/recipe.hpp"
#include "core/map/search_sketch.hpp"
#include "core/generate/scenario_data.hpp"
#include "core/generate/start_finder.hpp"
#include "core/mission/io/checks.hpp"
#include "core/mission/io/json_read.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/mission/io/schema_check.hpp"
#include "core/sim/fake/fake_sim.hpp"
#include "core/util/main_queue.hpp"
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

TEST_CASE("generate: recipes: medevac and GA explore legs")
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

  const recipe ga = ga_explore_recipe_cai();
  CHECK(ga.plane == mx::db::plane_category::props);   // by the mission type
  const leg_step delivery = ga.step_for_leg_cai(0, 3);
  CHECK(delivery.role == leg_role::landing);
  CHECK(delivery.max_nm == doctest::Approx(k_ga_default_max_leg_nm));
  CHECK(delivery.min_nm == doctest::Approx(k_ga_default_max_leg_nm * k_ga_shortest_leg_part));
  CHECK(ga_leg_ring_cai(delivery, 1000.0).max_nm == doctest::Approx(k_ga_max_max_leg_nm));
  REQUIRE(delivery.order.size() == 3);
  CHECK(delivery.order[1].ring_scale == doctest::Approx(k_wider_ring_scale));
  CHECK(delivery.order.back().kind == place_kind::start_point);

  CHECK(mission_type_from_key_cai(mission_type_key_cai(mission_type::medevac)) == mission_type::medevac);
  CHECK(recipe_for_cai(mission_type::ga_explore).title == "GA: explore nearby airports");
  CHECK(mission_type_from_key_cai("cargo") == mission_type::ga_explore);   // saved by builds 82-86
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

  // the wider ring: GA explore finds the far airport (100 nm; the ring is 41..62) on its second try
  auto airports = std::make_shared<fixed_place_source_cai>(
    "airports", std::vector<place>{ make_place_cai(place_kind::airport, "far_field", 32.0 + 100.0 / 60.0, 35.0) });
  const leg_step delivery = ga_explore_recipe_cai().step_for_leg_cai(0, 3);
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

// ======================================================================================
// build 83: OpenStreetMap sources (local database, Overpass), terrain checks
// ======================================================================================

namespace
{

// One OSM v2 geometry: zigzag LEB128 deltas of degrees * 1e7 (lat, lon) - as in test_db.cpp
std::string encode_osm_way_cai(const std::vector<std::pair<double, double>>& points)
{
  std::string  out;
  std::int64_t last_lat = 0;
  std::int64_t last_lon = 0;
  auto         lmbda_put = [&](std::int64_t value) {
    std::uint64_t zigzag = (static_cast<std::uint64_t>(value) << 1) ^ static_cast<std::uint64_t>(value >> 63);
    do
    {
      auto byte = static_cast<unsigned char>(zigzag & 0x7F);
      zigzag >>= 7;
      if (zigzag != 0)
        byte |= 0x80;
      out += static_cast<char>(byte);
    } while (zigzag != 0);
  };
  for (const auto& [lat, lon] : points)
  {
    const auto lat_e7 = static_cast<std::int64_t>(std::llround(lat * 1e7));
    const auto lon_e7 = static_cast<std::int64_t>(std::llround(lon * 1e7));
    lmbda_put(lat_e7 - last_lat);
    lmbda_put(lon_e7 - last_lon);
    last_lat = lat_e7;
    last_lon = lon_e7;
  }
  return out;
}

std::string hex_cai(const std::string& bytes)
{
  std::string text;
  for (const char raw : bytes)
    text += fmt::format("{:02x}", static_cast<unsigned char>(raw));
  return text;
}

// a small OSM v2 file (v3's build_db.py schema, the columns the queries use)
void make_osm_v2_file_cai(const std::filesystem::path& file)
{
  mx::db::database osm;
  REQUIRE(osm.open_cai(file));
  REQUIRE(osm.exec_cai(R"(
    create table meta (key text primary key, value text);
    insert into meta values ('schema_version', '11');
    create table bounds (min_lat real, max_lat real, min_lon real, max_lon real);
    insert into bounds values (31.5, 32.5, 34.5, 35.5);
    create table way_class (id integer primary key, name text);
    insert into way_class values (1, 'residential'), (2, 'path');
    create table ways (id integer primary key, label text, name text, ref text, class integer, surface text, length_m real,
                       nodes integer, geom blob, clat real, clon real);
    create virtual table ways_rtree using rtree(id, min_lat, max_lat, min_lon, max_lon);
    create table trails (id integer primary key, label text, name text, ref text, class integer, surface text, sac_scale text,
                         mtb_scale text, bicycle text, foot text, length_m real, piste integer, piste_type integer,
                         piste_difficulty integer, nodes integer, geom blob, clat real, clon real);
    create virtual table trails_rtree using rtree(id, min_lat, max_lat, min_lon, max_lon);
    create table piste_type (id integer primary key, name text);
    create table piste_difficulty (id integer primary key, name text);
    create table places (id integer primary key, kind text, name text, name_en text, icao text, faa text, iata text, ref text,
                         address text, emergency_room integer, helipad_near integer, lat real, lon real);
    insert into places values (1, 'hospital', 'North Hospital', '', '', '', '', '', 'Main St 5', 1, 1, 32.1, 35.0);
    insert into places values (2, 'hospital', 'Far Hospital', '', '', '', '', '', '', 0, 0, 33.5, 35.0);
    insert into places values (3, 'heliport', 'Not a hospital', '', '', '', '', '', '', 0, 0, 32.05, 35.0);
  )"));
  // a road east of 32.0,35.0 (about 6..9 nm) and a trail north (about 12 nm)
  const std::string road = encode_osm_way_cai({ { 32.0, 35.12 }, { 32.0, 35.15 }, { 32.0, 35.18 } });
  REQUIRE(osm.exec_cai(fmt::format("insert into ways values (10, 'Hill Road', 'Hill Road', '', 1, 'asphalt', 500, 3, x'{}', 32.0, 35.15)", hex_cai(road))));
  REQUIRE(osm.exec_cai("insert into ways_rtree values (10, 320000000, 320000000, 351200000, 351800000)"));
  const std::string trail = encode_osm_way_cai({ { 32.2, 35.0 }, { 32.21, 35.0 } });
  REQUIRE(osm.exec_cai(fmt::format(
    "insert into trails values (20, '', 'Ridge Trail', '', 2, 'gravel', 'hiking', '', '', '', 300, 0, null, null, 2, x'{}', 32.205, 35.0)", hex_cai(trail))));
  REQUIRE(osm.exec_cai("insert into trails_rtree values (20, 322000000, 322100000, 350000000, 350000000)"));
}

std::filesystem::path fresh_folder_cai(const char* name)
{
  const auto folder = std::filesystem::temp_directory_path() / name;
  std::error_code error;
  std::filesystem::remove_all(folder, error);
  std::filesystem::create_directories(folder);
  return folder;
}

place_query query_at_cai(place_kind kind, double min_nm, double max_nm)
{
  place_query query;
  query.kind     = kind;
  query.from_lat = 32.0;
  query.from_lon = 35.0;
  query.min_nm   = min_nm;
  query.max_nm   = max_nm;
  query.seed     = 77;
  return query;
}

const char* k_overpass_hospitals_json = R"({"version":0.6,"elements":[
  {"type":"node","id":1,"lat":32.1,"lon":35.0,"tags":{"amenity":"hospital","name":"North Hospital","emergency":"yes","addr:street":"Main St","addr:housenumber":"5"}},
  {"type":"way","id":2,"center":{"lat":32.0,"lon":35.1},"tags":{"amenity":"hospital"}},
  {"type":"relation","id":3,"tags":{"amenity":"hospital","name":"No position"}},
  {"type":"node","id":4,"lat":32.0012,"lon":35.1,"tags":{"aeroway":"helipad"}}
]})";

const char* k_overpass_roads_json = R"({"elements":[
  {"type":"way","id":10,"tags":{"highway":"residential","name":"Hill Road","surface":"asphalt"},
   "geometry":[{"lat":32.0,"lon":35.12},{"lat":32.0,"lon":35.15},{"lat":32.0,"lon":35.18}]},
  {"type":"way","id":11,"tags":{"highway":"track"},"geometry":[{"lat":33.0,"lon":35.0}]}
]})";

} // namespace

TEST_CASE("generate: boxes, picked points, url encoding, text hash")
{
  const geo_box box = box_around_cai(32.0, 35.0, 30.0);
  CHECK(box.south == doctest::Approx(31.5));
  CHECK(box.north == doctest::Approx(32.5));
  CHECK(box.east - box.west > 1.0);   // wider in longitude than latitude at 32 N
  const geo_box grid = box_on_grid_cai({ 31.53, 31.97, 34.41, 35.02 }, 0.1);
  CHECK(grid.south == doctest::Approx(31.5));
  CHECK(grid.north == doctest::Approx(32.0));
  CHECK(grid.west == doctest::Approx(34.4));
  CHECK(grid.east == doctest::Approx(35.1));

  double lat = 0.0;
  double lon = 0.0;
  REQUIRE(parse_picked_node_cai("32.10000000,34.10000000,180.00", lat, lon));
  CHECK(lat == doctest::Approx(32.1));
  CHECK(lon == doctest::Approx(34.1));
  CHECK_FALSE(parse_picked_node_cai("x,y", lat, lon));
  CHECK_FALSE(parse_picked_node_cai("95.0,10.0,0", lat, lon));

  CHECK(url_encode_cai("a b=[c];\"d\"") == "a%20b%3D%5Bc%5D%3B%22d%22");
  CHECK(text_hash_cai("overpass") == text_hash_cai("overpass"));
  CHECK(text_hash_cai("overpass") != text_hash_cai("overpasS"));
}

TEST_CASE("generate: Overpass answers become places")
{
  std::string error;
  auto        hospitals = parse_overpass_places_cai(k_overpass_hospitals_json, query_at_cai(place_kind::hospital, 0.0, 40.0), error);
  CHECK(error.empty());
  REQUIRE(hospitals.size() == 2);   // the relation has no position
  CHECK(hospitals[0].id == "osm:node/1");
  CHECK(hospitals[0].name == "North Hospital");
  CHECK(hospitals[0].detail == "hospital, Main St 5 (emergency room)");
  CHECK(hospitals[1].name == "Hospital");
  CHECK(hospitals[1].lon == doctest::Approx(35.1));
  // 101 fix1: the helipad (about 130 m away) is the second hospital's, not a place of its own
  CHECK_FALSE(hospitals[0].pad_at.has_value());
  REQUIRE(hospitals[1].pad_at.has_value());
  CHECK(hospitals[1].pad_at->first == doctest::Approx(32.0012));
  CHECK(hospitals[1].detail == "hospital (helipad)");

  const auto roads = parse_overpass_places_cai(k_overpass_roads_json, query_at_cai(place_kind::osm_spot, 5.0, 20.0), error);
  REQUIRE(roads.size() == 1);   // the track is 60 nm away
  CHECK(roads[0].id == "osm:way/10");
  CHECK(roads[0].name == "Hill Road");
  CHECK(roads[0].detail == "residential (asphalt)");
  CHECK(roads[0].lat == doctest::Approx(32.0));
  // the same seed: the same point of the road
  CHECK(parse_overpass_places_cai(k_overpass_roads_json, query_at_cai(place_kind::osm_spot, 5.0, 20.0), error)[0].lon == doctest::Approx(roads[0].lon));

  CHECK(parse_overpass_places_cai("<html>busy</html>", query_at_cai(place_kind::hospital, 0.0, 40.0), error).empty());
  CHECK(error.find("not JSON") != std::string::npos);
  parse_overpass_places_cai(R"({"remark":"runtime error: Query timed out"})", query_at_cai(place_kind::hospital, 0.0, 40.0), error);
  CHECK(error == "runtime error: Query timed out");
}

TEST_CASE("generate: the Overpass source: next server, cache, cancel")
{
  clear_query_text_overrides_cai();
  const auto cache = fresh_folder_cai("mx_test_overpass_cache");
  std::vector<mx::util::http_request> sent;
  overpass_source_cai source(cache, [&](const mx::util::http_request& request) {
    sent.push_back(request);
    mx::util::http_result answer;
    if (sent.size() == 1)
    {
      answer.error = "Timeout was reached";   // the first server
      return answer;
    }
    answer.ok     = true;
    answer.status = 200;
    answer.body   = k_overpass_hospitals_json;
    return answer;
  });
  CHECK(source.serves_cai(place_kind::hospital));
  CHECK_FALSE(source.serves_cai(place_kind::airport));

  const auto query  = query_at_cai(place_kind::hospital, 0.0, 40.0);
  auto       result = source.find_cai(query, {});
  CHECK(result.error.empty());
  CHECK(result.places.size() == 2);
  REQUIRE(sent.size() == 2);
  CHECK(sent[0].url != sent[1].url);
  REQUIRE(sent[1].post_body.has_value());
  CHECK(sent[1].post_body->rfind("data=", 0) == 0);
  CHECK(sent[1].post_body->find("amenity") != std::string::npos);
  CHECK(sent[1].headers.front() == k_overpass_post_header);
  CHECK(sent[1].timeout_s == k_overpass_timeout_s);

  // the same search again: from the cache, nothing sent
  result = source.find_cai(query, {});
  CHECK(result.places.size() == 2);
  CHECK(sent.size() == 2);

  // a different area: sent again; Cancel before the request
  auto moved     = query;
  moved.from_lat = 40.0;
  result         = source.find_cai(moved, []() { return true; });
  CHECK(result.cancelled);
  CHECK(sent.size() == 2);

  // every server fails: an error, no places
  overpass_source_cai failing({}, [](const mx::util::http_request&) {
    mx::util::http_result answer;
    answer.ok     = true;
    answer.status = 200;
    answer.body   = "<html>too busy</html>";
    return answer;
  });
  result = failing.find_cai(query, {});
  CHECK(result.places.empty());
  CHECK(result.error.find("not JSON") != std::string::npos);

  std::error_code error;
  std::filesystem::remove_all(cache, error);
}

// build 88: Settings > Generate: the servers, tries, the wait after 429, v3's list
TEST_CASE("generate: the Overpass settings: servers, tries, 429, v3 import")
{
  clear_query_text_overrides_cai();
  mx::settings::settings_data settings;
  CHECK(settings.overpass_servers.size() == 4);   // 102 fix3: two ticked, two backups
  CHECK(settings.overpass_servers[0].url == "https://overpass-api.de/api/interpreter");
  CHECK_FALSE(settings.overpass_servers[3].use);
  settings.overpass_servers[1].use = false;
  settings.overpass_servers[2].use = true;
  auto options = options_from_settings_cai(settings);
  CHECK(options.from_settings);
  REQUIRE(options.servers.size() == 2);
  CHECK(options.servers[1] == settings.overpass_servers[2].url);
  CHECK(options.tries == mx::settings::k_default_overpass_tries);
  settings.overpass_only_first = true;
  CHECK(options_from_settings_cai(settings).servers.size() == 1);

  // two tries per server, no wait: server 1 answers 429 twice, server 2 answers
  std::vector<std::string> asked;
  overpass_source_cai      source({}, [&](const mx::util::http_request& request) {
    asked.push_back(request.url);
    mx::util::http_result answer;
    if (asked.size() <= 2)
    {
      answer.status = 429;
      answer.error  = "HTTP 429";
      return answer;
    }
    answer.ok     = true;
    answer.status = 200;
    answer.body   = k_overpass_hospitals_json;
    return answer;
  });
  overpass_options two_tries;
  two_tries.from_settings = true;
  two_tries.servers       = { "https://one.example/api", "https://two.example/api" };
  two_tries.tries         = 2;
  source.set_options_cai(two_tries);
  auto result = source.find_cai(query_at_cai(place_kind::hospital, 0.0, 40.0), {});
  CHECK(result.error.empty());
  REQUIRE(asked.size() == 3);
  CHECK(asked[0] == asked[1]);
  CHECK(asked[2] == "https://two.example/api");

  // nothing ticked: an error, nothing sent
  asked.clear();
  overpass_options none;
  none.from_settings = true;
  source.set_options_cai(none);
  result = source.find_cai(query_at_cai(place_kind::hospital, 10.0, 40.0), {});
  CHECK(asked.empty());
  CHECK(result.error.find("no Overpass server") != std::string::npos);

  // every server fails: the error lists what each said
  overpass_source_cai failing({}, [](const mx::util::http_request&) {
    mx::util::http_result answer;
    answer.status = 504;
    answer.error  = "HTTP 504";
    return answer;
  });
  failing.set_options_cai(two_tries);
  result = failing.find_cai(query_at_cai(place_kind::hospital, 20.0, 40.0), {});
  CHECK(result.error.find("did not answer") != std::string::npos);
  CHECK(result.error.find("one.example: 504") != std::string::npos);

  // v3's preferences: its pick first, "lock to my pick"
  const auto folder = fresh_folder_cai("mx_test_v3_pref");
  const auto file   = folder / k_v3_preferences_file;
  {
    std::ofstream output(file);
    output << "<MISSIONX><overpass><url>http://localhost:8080/api/interpreter</url>"
              "<url>https://overpass-api.de/api/interpreter</url><url>https://overpass.kumi.systems/api/interpreter</url></overpass>"
              "<setup><setup_lock_overpass_url_to_user_pick type=\"1\">true</setup_lock_overpass_url_to_user_pick>"
              "<overpass_url type=\"6\">https://overpass.kumi.systems/api/interpreter</overpass_url></setup></MISSIONX>";
  }
  const auto imported = read_v3_overpass_servers_cai(file);
  CHECK(imported.found);
  REQUIRE(imported.servers.size() == 3);
  CHECK(imported.servers[0].url == "https://overpass.kumi.systems/api/interpreter");
  CHECK(imported.servers[1].url == "http://localhost:8080/api/interpreter");
  CHECK(imported.only_first);
  CHECK_FALSE(read_v3_overpass_servers_cai(folder / "none.xml").found);

  // the settings file keeps them
  std::string error_text;
  const auto  settings_file = folder / "settings.json";
  mx::settings::settings_data saved;
  REQUIRE(saved.load_cai(settings_file, error_text));   // missing: the defaults, saved here
  saved.overpass_servers = imported.servers;
  saved.overpass_tries   = 3;
  REQUIRE(saved.save_cai(error_text));
  mx::settings::settings_data loaded;
  REQUIRE(loaded.load_cai(settings_file, error_text));
  CHECK(loaded.overpass_servers == imported.servers);
  CHECK(loaded.overpass_tries == 3);

  std::error_code error;
  std::filesystem::remove_all(folder, error);
}

// build 91: one short reason per server; a server written twice is asked once
TEST_CASE("generate: Overpass: short reasons, no repeated servers")
{
  clear_query_text_overrides_cai();
  CHECK(short_reason_cai("Could not connect to server (Failed to connect to localhost port 8080 after 0 ms: Could not connect to server)") == "no connection");
  CHECK(short_reason_cai("Operation timed out after 10001 milliseconds") == "time-out");
  CHECK(short_reason_cai("Could not resolve host: nowhere.example") == "name not found");
  CHECK(short_reason_cai("") == "no answer");
  CHECK(same_server_key_cai("HTTP://LocalHost:8080/api/interpreter/") == same_server_key_cai("http://localhost:8080/api/interpreter"));
  CHECK(same_server_key_cai("https://a.example/API") != same_server_key_cai("https://a.example/api"));   // the path keeps its case

  std::vector<mx::settings::overpass_server> servers = { { "http://localhost:8080/api/interpreter", true },
                                                         { "https://overpass-api.de/api/interpreter", true },
                                                         { "HTTP://localhost:8080/api/interpreter/", false } };
  drop_repeated_servers_cai(servers);
  REQUIRE(servers.size() == 2);
  CHECK(servers[0].url == "http://localhost:8080/api/interpreter");

  // two tries of one server that cannot be reached, and another that answers 504: one entry each
  overpass_source_cai failing({}, [](const mx::util::http_request& request) {
    mx::util::http_result answer;
    if (request.url.find("localhost") != std::string::npos)
      answer.error = "Could not connect to server (Failed to connect to localhost port 8080 after 0 ms: Could not connect to server)";
    else
    {
      answer.status = 504;
      answer.error  = "HTTP 504";
    }
    return answer;
  });
  overpass_options options;
  options.from_settings = true;
  options.servers       = { "http://localhost:8080/api/interpreter", "https://overpass-api.de/api/interpreter" };
  options.tries         = 2;
  failing.set_options_cai(options);
  const auto result = failing.find_cai(query_at_cai(place_kind::hospital, 30.0, 40.0), {});
  CHECK(result.error == "did not answer (localhost:8080: no connection, overpass-api.de: 504)");
}

TEST_CASE("generate: the local OSM database source")
{
  clear_query_text_overrides_cai();
  const auto folder = fresh_folder_cai("mx_test_osm_db");
  osm_db_source_cai empty_source(folder);
  CHECK(empty_source.find_cai(query_at_cai(place_kind::hospital, 0.0, 40.0), {}).places.empty());   // no files: no error
  CHECK(empty_source.find_cai(query_at_cai(place_kind::hospital, 0.0, 40.0), {}).error.empty());

  make_osm_v2_file_cai(folder / "israel_north.db");
  {
    std::ofstream junk(folder / "readme.txt");
    junk << "not a database";
  }
  osm_db_source_cai source(folder);
  CHECK(source.osm_files_cai().size() == 2);

  auto result = source.find_cai(query_at_cai(place_kind::hospital, 0.0, 40.0), {});
  CHECK(result.error.empty());
  REQUIRE(result.places.size() == 1);   // the far one is out of the ring, the heliport is not a hospital
  CHECK(result.places[0].id == "osmdb:place/1");
  CHECK(result.places[0].name == "North Hospital");
  CHECK(result.places[0].detail == "hospital, Main St 5 (emergency room, helipad)");

  result = source.find_cai(query_at_cai(place_kind::osm_spot, 5.0, 20.0), {});
  CHECK(result.error.empty());
  std::vector<std::string> ids;
  for (const auto& found : result.places)
    ids.push_back(found.id);
  std::sort(ids.begin(), ids.end());
  CHECK(ids == std::vector<std::string>{ "osmdb:road/10", "osmdb:trail/20" });
  for (const auto& found : result.places)
    if (found.id == "osmdb:road/10")
    {
      CHECK(found.name == "Hill Road");
      CHECK(found.detail == "residential (asphalt)");
    }
    else
    {
      CHECK(found.name == "Ridge Trail");
      CHECK(found.detail == "path (hiking, gravel)");
    }

  // outside the file's bounds: skipped
  auto far_query     = query_at_cai(place_kind::hospital, 0.0, 10.0);
  far_query.from_lat = 45.0;
  CHECK(source.find_cai(far_query, {}).places.empty());
  // cancel
  CHECK(source.find_cai(query_at_cai(place_kind::hospital, 0.0, 40.0), []() { return true; }).cancelled);

  std::error_code error;
  std::filesystem::remove_all(folder, error);
}

TEST_CASE("generate: terrain checks: flat and dry, steep, water, not known")
{
  auto lmbda_flat = [](double, double) { return std::optional<mx::sim::terrain_sample>(mx::sim::terrain_sample{ 120.0, false }); };
  point_check check = check_point_cai(32.0, 35.0, lmbda_flat);
  CHECK(check.known);
  CHECK(check.slope_deg == doctest::Approx(0.0));
  CHECK(point_suits_landing_cai(check));

  // 5 m up for every 0.0001 deg north: steep
  auto lmbda_steep = [](double lat, double) {
    return std::optional<mx::sim::terrain_sample>(mx::sim::terrain_sample{ (lat - 32.0) * 50000.0, false });
  };
  check = check_point_cai(32.0, 35.0, lmbda_steep);
  CHECK(check.slope_deg > k_max_landing_slope_deg);
  CHECK_FALSE(point_suits_landing_cai(check));

  auto lmbda_wet = [](double, double) { return std::optional<mx::sim::terrain_sample>(mx::sim::terrain_sample{ 0.0, true }); };
  CHECK_FALSE(point_suits_landing_cai(check_point_cai(32.0, 35.0, lmbda_wet)));
  CHECK(describe_point_check_cai(check_point_cai(32.0, 35.0, lmbda_wet)).find("water") != std::string::npos);

  auto lmbda_unknown = [](double, double) { return std::optional<mx::sim::terrain_sample>{}; };
  check = check_point_cai(32.0, 35.0, lmbda_unknown);
  CHECK_FALSE(check.known);
  CHECK(point_suits_landing_cai(check));
  CHECK_FALSE(check_point_cai(32.0, 35.0, {}).known);

  // through the main queue: the worker waits, the "main thread" runs the probe
  mx::util::main_queue_cai queue;
  mx::sim::fake_sim_cai    sim;
  sim.m_terrain             = mx::sim::terrain_sample{ 55.0, false };
  const terrain_fn probe    = main_thread_terrain_cai(queue, sim);
  std::optional<mx::sim::terrain_sample> answer;
  std::thread worker([&]() { answer = probe(32.0, 35.0); });
  for (int round = 0; round < 400 && !answer; ++round)
  {
    queue.run_pending_cai();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  worker.join();
  REQUIRE(answer.has_value());
  CHECK(answer->elev_m == doctest::Approx(55.0));

  // 112: a landing-spot check asks its five places in one job (one trip to the main thread)
  point_check batched;
  bool        done = false;
  int         jobs = 0;
  std::thread checker([&]() {
    batched = check_point_cai(32.0, 35.0, probe);
    done  = true;
  });
  for (int round = 0; round < 400 && !done; ++round)
  {
    jobs += queue.run_pending_cai();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  checker.join();
  CHECK(batched.known);
  CHECK(jobs == 1);
}

TEST_CASE("generate: a medevac pick up skips spots that are not landing spots")
{
  // three spots east; the terrain is water at the first two the pick may choose
  auto spots = std::make_shared<fixed_place_source_cai>(
    "spots", std::vector<place>{ make_place_cai(place_kind::osm_spot, "spot_a", 32.0, 35.15), make_place_cai(place_kind::osm_spot, "spot_b", 32.0, 35.16),
                                 make_place_cai(place_kind::osm_spot, "spot_c", 32.0, 35.17) });
  std::vector<double> wet_lons = { 35.15, 35.16 };
  terrain_fn          terrain  = [&](double, double lon) {
    for (const double wet_lon : wet_lons)
      if (std::fabs(lon - wet_lon) < 0.001)
        return std::optional<mx::sim::terrain_sample>(mx::sim::terrain_sample{ 0.0, true });
    return std::optional<mx::sim::terrain_sample>(mx::sim::terrain_sample{ 300.0, false });
  };
  build_state state;
  state.lat       = 32.0;
  state.lon       = 35.0;
  state.leg_count = 3;
  const leg_step pickup = medevac_recipe_cai().step_for_leg_cai(0, 3);
  CHECK(pickup.landing_spot);
  std::mt19937  rng(3);
  target_result found = find_leg_target_cai(pickup, state, { spots }, rng, {}, {}, terrain);
  REQUIRE(found.target.has_value());
  CHECK(found.target->id == "spot_c");

  // all wet: no spot from this source; the next kinds have no source -> nothing
  wet_lons.push_back(35.17);
  found = find_leg_target_cai(pickup, state, { spots }, rng, {}, {}, terrain);
  CHECK_FALSE(found.target.has_value());
  // no terrain function: not checked, a spot is taken
  found = find_leg_target_cai(pickup, state, { spots }, rng, {}, {});
  CHECK(found.target.has_value());
}

// ======================================================================================
// build 84: the Medevac data (v3's scenarios and scenes), the leg contents, one mission
// ======================================================================================

namespace
{

const mx::generate::scenario_data& medevac_data_cai()
{
  static const mx::generate::scenario_data data = [] {
    std::string error;
    auto        loaded = load_scenario_data_cai(std::filesystem::path(MX_SOURCE_DIR) / "assets" / k_medevac_data_file, error);
    REQUIRE_MESSAGE(loaded.has_value(), error);
    return *loaded;
  }();
  return data;
}

} // namespace

TEST_CASE("generate: the Medevac data from v3: scenarios, filters, scenes, pools")
{
  const auto& data = medevac_data_cai();
  REQUIRE(data.scenarios.size() == 7);   // 102 fix7: + ski_rescue
  CHECK(data.filters.at("main_road") == std::vector<std::string>{ "motorway", "trunk", "primary", "secondary" });
  CHECK(data.filters.at("trail") == std::vector<std::string>{ "path", "footway", "bridleway" });
  for (const auto& candidate : data.scenarios)
  {
    CHECK_FALSE(candidate.story.empty());
    CHECK(data.filters.count(candidate.pickup.filter) == 1);
    for (const auto& scene : candidate.pickup.scenes)
      CHECK_MESSAGE(data.scenes.count(scene) == 1, scene);
  }
  // every object of every scene draws from a pool that has files
  for (const auto& [name, variants] : data.scenes)
    for (const auto& variant : variants)
      for (const auto& object : variant)
      {
        const std::string where = name + "/" + object.name;
        CHECK_MESSAGE(!data.pools.at(object.pool).empty(), where);
      }
  REQUIRE_FALSE(data.hospital_scene.empty());

  std::string error;
  CHECK_FALSE(parse_scenario_data_cai("{\"format\": 99}", error).has_value());
  CHECK(error.find("format 99") != std::string::npos);
  CHECK_FALSE(parse_scenario_data_cai("[", error).has_value());
}

TEST_CASE("generate: a scenario by id or by weight; its roads; its scene lined up with the road")
{
  const auto&  data = medevac_data_cai();
  std::mt19937 rng(11);
  const auto*  trail = pick_scenario_cai(data, "mountain_rescue", "helos", rng);
  REQUIRE(trail != nullptr);
  CHECK(trail->pickup.way == "trail");
  CHECK(pick_scenario_cai(data, "no_such", "helos", rng) != nullptr);     // by weight instead
  CHECK(pick_scenario_cai(data, k_scenario_any, "jets", rng) == nullptr); // all are for helicopters

  // "any" follows the weights: main_road (30) comes more often than school_bus (10)
  int main_road = 0;
  int school_bus = 0;
  for (int round = 0; round < 2000; ++round)
  {
    const auto* chosen = pick_scenario_cai(data, k_scenario_any, "helos", rng);
    REQUIRE(chosen != nullptr);
    main_road += chosen->id == "main_road" ? 1 : 0;
    school_bus += chosen->id == "school_bus" ? 1 : 0;
  }
  CHECK(main_road > school_bus * 2);

  leg_step pickup = medevac_recipe_cai().step_for_leg_cai(0, 3);
  apply_scenario_cai(pickup, *trail, data);
  CHECK(pickup.way_kind == "trail");
  CHECK(pickup.way_classes == data.filters.at("trail"));
  leg_step hospital = medevac_recipe_cai().step_for_leg_cai(1, 3);
  apply_scenario_cai(hospital, *trail, data);
  CHECK(hospital.way_classes.empty());   // only pick-ups

  // the head-on scene on a road running east: the first wreck 30 m east of the spot
  const auto& head_on = data.scenes.at("acc_head_on");
  std::mt19937 scene_rng(5);
  const auto   placed = place_scene_cai(head_on, data, 32.0, 35.0, 90.0, scene_rng);
  REQUIRE_FALSE(placed.empty());
  const auto wreck = std::find_if(placed.begin(), placed.end(), [](const placed_object& object) { return object.name == "wreck_a"; });
  REQUIRE(wreck != placed.end());
  CHECK(wreck->lat == doctest::Approx(32.0).epsilon(1e-6));
  CHECK(wreck->lon > 35.0);
  CHECK(mx::engine::distance_m_cai({ 32.0, 35.0 }, { wreck->lat, wreck->lon }) == doctest::Approx(30.0).epsilon(0.01));
  CHECK(wreck->heading_deg == doctest::Approx(90.0).epsilon(0.15));   // +- 10 degrees
  // optional objects ("60%") come and go, the fixed ones always
  std::size_t smallest = placed.size();
  std::size_t largest  = placed.size();
  for (std::uint32_t seed = 1; seed < 40; ++seed)
  {
    std::mt19937 other(seed);
    const auto   count = place_scene_cai(head_on, data, 32.0, 35.0, 90.0, other).size();
    smallest           = std::min(smallest, count);
    largest            = std::max(largest, count);
  }
  CHECK(smallest < largest);
  CHECK(largest <= head_on.front().size());
}

TEST_CASE("generate: the scenario's classes reach the OSM sources")
{
  clear_query_text_overrides_cai();
  // the local database: only primary..: the residential "Hill Road" is left out; trail only: the trail
  const auto folder = fresh_folder_cai("mx_test_osm_db_classes");
  make_osm_v2_file_cai(folder / "area.db");
  osm_db_source_cai source(folder);
  auto query        = query_at_cai(place_kind::osm_spot, 5.0, 20.0);
  query.way_kind    = "road";
  query.way_classes = { "motorway", "trunk", "primary", "secondary" };
  CHECK(source.find_cai(query, {}).places.empty());
  query.way_classes = { "residential" };
  auto result       = source.find_cai(query, {});
  REQUIRE(result.places.size() == 1);
  CHECK(result.places[0].id == "osmdb:road/10");
  REQUIRE(result.places[0].way_bearing_deg.has_value());   // mx_way_pick_node's bearing: the road runs east-west
  CHECK(std::fabs(std::fmod(*result.places[0].way_bearing_deg + 360.0, 180.0) - 90.0) < 1.0);
  query.way_kind = "trail";
  query.way_classes.clear();
  result = source.find_cai(query, {});
  REQUIRE(result.places.size() == 1);
  CHECK(result.places[0].id == "osmdb:trail/20");
  query.way_classes = { "bad'name", "path" };   // only safe names reach the SQL
  CHECK(source.find_cai(query, {}).places.size() == 1);

  // Overpass: the classes go into the query; the road's bearing comes from its points
  std::string sent_query;
  overpass_source_cai web({}, [&](const mx::util::http_request& request) {
    sent_query = *request.post_body;
    mx::util::http_result answer;
    answer.ok   = true;
    answer.body = k_overpass_roads_json;
    return answer;
  });
  auto web_query        = query_at_cai(place_kind::osm_spot, 5.0, 20.0);
  web_query.way_classes = { "residential", "track" };
  const auto web_result = web.find_cai(web_query, {});
  CHECK(sent_query.find(url_encode_cai("^(residential|track)$")) != std::string::npos);
  REQUIRE(web_result.places.size() == 1);
  REQUIRE(web_result.places[0].way_bearing_deg.has_value());
  CHECK(std::fabs(std::fmod(*web_result.places[0].way_bearing_deg + 360.0, 180.0) - 90.0) < 1.0);
  web_query.way_classes.clear();
  web_query.way_kind = "trail";
  web.find_cai(web_query, {});
  CHECK(sent_query.find(url_encode_cai("^(path|footway|bridleway)$")) != std::string::npos);

  std::error_code error;
  std::filesystem::remove_all(folder, error);
}

TEST_CASE("generate: legs built from their places make a mission that passes the checks")
{
  clear_query_text_overrides_cai();
  const auto&  data = medevac_data_cai();
  std::mt19937 rng(21);
  const auto*  chosen = pick_scenario_cai(data, "main_road", "helos", rng);
  REQUIRE(chosen != nullptr);

  place start = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  start.icao  = "AAA1";
  start.name  = "Home Field";
  mx::mission::mission generated = new_generated_mission_cai(medevac_recipe_cai(), start, chosen->story);

  // leg 1: a pick-up on a road (with the scene), leg 2: the hospital, leg 3: back to base
  place spot           = make_place_cai(place_kind::osm_spot, "osm:way/10", 32.0, 35.15);
  spot.name            = "Hill Road";
  spot.detail          = "primary (asphalt)";
  spot.way_bearing_deg = 90.0;
  leg_build_input input;
  input.role          = leg_role::pickup;
  input.target        = spot;
  input.leg_index     = 0;
  input.scenario_used = chosen;
  input.data          = &data;
  input.seed          = 99;
  built_leg pickup    = build_leg_cai(input);
  CHECK(pickup.leg.id == "leg_01");
  CHECK(pickup.leg.target.task == "leg_01_arrive");
  REQUIRE(pickup.messages.size() == 3);
  CHECK(pickup.messages[0].text.lines[0].rfind(chosen->story, 0) == 0);   // the story first
  CHECK(pickup.messages[0].text.lines[0].find("Hill Road (primary (asphalt))") != std::string::npos);
  CHECK_FALSE(pickup.leg.instances.empty());
  CHECK_FALSE(pickup.objects.empty());
  REQUIRE(pickup.triggers.size() == 1);
  const auto& land = std::get<mx::mission::task_land_hover>(pickup.leg.tasks[0].kind);
  CHECK(land.land->radius_m == doctest::Approx(k_scene_land_radius_m));
  REQUIRE(land.hover.has_value());   // 102 fix7: a road accident: land only
  CHECK_FALSE(mx::mission::hover_allowed_cai(land));
  add_built_leg_cai(generated, pickup);

  place hospital = make_place_cai(place_kind::hospital, "osm:node/1", 32.1, 35.0);
  hospital.name  = "North Hospital";
  input          = leg_build_input{};
  input.role     = leg_role::hospital;
  input.target   = hospital;
  input.leg_index = 1;
  input.data     = &data;
  input.seed     = 7;
  built_leg to_hospital = build_leg_cai(input);
  CHECK(to_hospital.messages[0].text.lines[0].rfind("Take the patient to North Hospital.", 0) == 0);
  // 101 fix1: no helipad known: 100 m with the rings, and a warning (in the start message too)
  CHECK(std::get<mx::mission::task_land_hover>(to_hospital.leg.tasks[0].kind).land->radius_m == doctest::Approx(k_hospital_no_pad_radius_m));
  CHECK(to_hospital.land_warning.find("No helipad is known at North Hospital") != std::string::npos);
  CHECK(to_hospital.messages[0].text.lines[0].find("No helipad is known") != std::string::npos);
  CHECK(to_hospital.leg.instances.size() == 1);   // the ambulance
  add_built_leg_cai(generated, to_hospital);

  place home = start;
  home.kind  = place_kind::start_point;
  input      = leg_build_input{};
  input.role = leg_role::return_home;
  input.target    = home;
  input.leg_index = 2;
  add_built_leg_cai(generated, build_leg_cai(input));

  // a plane's leg: on the ground at the airport
  input            = leg_build_input{};
  input.role       = leg_role::landing;
  input.target     = start;
  input.leg_index  = 3;
  input.helicopter = false;
  const built_leg delivery = build_leg_cai(input);
  const auto&     on_ground = std::get<mx::mission::task_location>(delivery.leg.tasks[0].kind);
  CHECK(on_ground.on_ground == true);
  CHECK(delivery.leg.target.icao == "AAA1");

  // the reworded text from the config wins
  set_query_text_override_cai("leg_hospital_start", "Hospital: {name}!");
  input            = leg_build_input{};
  input.role       = leg_role::hospital;
  input.target     = hospital;
  input.leg_index  = 1;
  CHECK(build_leg_cai(input).messages[0].text.lines[0].rfind("Hospital: North Hospital!", 0) == 0);
  clear_query_text_overrides_cai();

  // the whole mission: the schema and checks 3-7 (no files: the file check is skipped)
  REQUIRE(generated.flight_plan.legs.size() == 3);
  const auto doc = mx::mission::io::write_mission_cai(generated);
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  mx::mission::io::load_report report;
  CHECK(checker.validate_cai(doc, report));
  mx::mission::io::check_options options;
  mx::mission::io::run_checks_cai(generated, options, report);
  for (const auto& found : report.results)
    if (found.level == mx::mission::io::severity::error)
      FAIL_CHECK(found.path << ": " << found.text);
  CHECK_FALSE(report.has_errors());
}

// ======================================================================================
// build 85: legs added in flight; the generated mission from Generate to its last leg
// ======================================================================================

namespace
{

// the fake plane at a place for some seconds (the engine runs every 0.5 s)
void fly_generated_cai(mx::sim::fake_sim_cai& sim, mx::engine::mission_runner_cai& runner, generated_session_cai* session, double lat, double lon,
                       double seconds, bool on_ground)
{
  sim.m_plane.lat              = lat;
  sim.m_plane.lon              = lon;
  sim.m_plane.on_ground        = on_ground;
  sim.m_plane.agl_m            = on_ground ? 0.0 : 300.0;
  sim.m_plane.ground_speed_mps = on_ground ? 0.0 : 50.0;
  for (double elapsed = 0.0; elapsed < seconds; elapsed += 0.5)
  {
    sim.m_time_sec += 0.5;
    runner.update_cai();
    if (session != nullptr)
      session->update_cai(&runner);
  }
}

// waits for the worker, running the session's update meanwhile
bool settle_cai(generated_session_cai& session, mx::engine::mission_runner_cai* runner)
{
  for (int round = 0; round < 400; ++round)
  {
    session.update_cai(runner);
    if (!session.building_cai())
    {
      session.update_cai(runner);
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return false;
}

std::shared_ptr<fixed_place_source_cai> medevac_places_cai()
{
  // around 32.0,35.0: road spots 8..10 nm east, a hospital 6 nm north
  std::vector<place> places = { make_place_cai(place_kind::osm_spot, "spot_1", 32.0, 35.15), make_place_cai(place_kind::osm_spot, "spot_2", 32.0, 35.17),
                                make_place_cai(place_kind::osm_spot, "spot_3", 32.0, 35.19), make_place_cai(place_kind::hospital, "hosp_1", 32.1, 35.0),
                                make_place_cai(place_kind::hospital, "hosp_2", 32.12, 35.02) };
  for (auto& item : places)
    item.name = item.id;
  return std::make_shared<fixed_place_source_cai>("test places", places);
}

} // namespace

TEST_CASE("engine: legs added while the mission is flown")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  build_state state;
  mx::mission::mission flown;
  flown.info.id    = "dyn";
  flown.info.title = "Dynamic";
  leg_build_input input;
  input.role       = leg_role::landing;
  input.target     = make_place_cai(place_kind::airport, "a", 32.1, 35.0);
  input.leg_index  = 0;
  input.helicopter = false;
  add_built_leg_cai(flown, build_leg_cai(input));

  mx::engine::mission_runner_cai runner(flown, sim);
  runner.set_more_legs_coming_cai(true);
  runner.start_cai();
  REQUIRE(runner.active_leg_cai() != nullptr);
  // leg 1 done: the runner waits, it does not end
  fly_generated_cai(sim, runner, nullptr, 32.1, 35.0, 12, true);
  CHECK(runner.state_cai() == mx::engine::run_state::running);
  CHECK(runner.waiting_for_leg_cai());
  CHECK(runner.active_leg_cai() == nullptr);

  // the next leg comes: it starts at once
  input.target    = make_place_cai(place_kind::airport, "b", 32.3, 35.0);
  input.leg_index = 1;
  auto second     = build_leg_cai(input);
  CHECK(runner.append_leg_cai(second.leg, second.messages, second.triggers, second.objects));
  CHECK_FALSE(runner.append_leg_cai(second.leg, {}, {}, {}));   // the same id twice
  REQUIRE(runner.active_leg_cai() != nullptr);
  CHECK(runner.active_leg_cai()->id == "leg_02");
  CHECK(runner.triggers_cai().size() == 2);
  CHECK_FALSE(runner.waiting_for_leg_cai());

  // the checkpoint between two legs waits again after a restore
  fly_generated_cai(sim, runner, nullptr, 32.3, 35.0, 12, true);
  CHECK(runner.waiting_for_leg_cai());
  const auto saved = runner.checkpoint_cai();
  mx::engine::mission_runner_cai again(runner.mission_cai(), sim);
  again.restore_cai(saved);
  CHECK(again.waiting_for_leg_cai());

  // nothing more comes: the mission ends with success
  runner.set_more_legs_coming_cai(false);
  CHECK(runner.state_cai() == mx::engine::run_state::success);
}

TEST_CASE("generate: the plan file keeps the choices, the start and the legs built")
{
  generate_plan plan;
  plan.choices.type          = mission_type::ga_explore;
  plan.choices.ga_landings   = 4;
  plan.choices.ga_max_leg_nm = 80.0;
  plan.choices.legs          = legs_plan::after_each;
  plan.choices.reveal_one_at_a_time = true;
  plan.air_start             = true;
  plan.next_step             = 2;
  plan.skipped               = { "Leg 2 (Delivery) skipped: none" };
  plan.choices.seed          = 1234;
  plan.choices.plane_type    = "props";
  plan.start                 = make_place_cai(place_kind::start_point, "start", 32.0, 35.0);
  plan.leg_count             = 4;
  place road                 = make_place_cai(place_kind::osm_spot, "osm:way/1", 32.1, 35.1);
  road.way_bearing_deg       = 45.0;
  plan.targets               = { road };
  plan.used_ids              = { "osm:way/1" };
  plan.scenario_ids          = { "main_road" };
  plan.mission_id            = "generated_ga_explore_x";
  std::string error;
  const auto  back = plan_from_json_cai(plan_to_json_cai(plan), error);
  REQUIRE_MESSAGE(back.has_value(), error);
  CHECK(back->choices.type == mission_type::ga_explore);
  CHECK(back->choices.ga_landings == 4);
  CHECK(back->choices.ga_max_leg_nm == doctest::Approx(80.0));
  CHECK(back->choices.legs == legs_plan::after_each);
  CHECK(back->choices.reveal_one_at_a_time);
  CHECK(back->air_start);
  CHECK(back->next_step == 2);
  CHECK(back->skipped == plan.skipped);
  CHECK(back->choices.seed == 1234);
  CHECK(back->start.lat == doctest::Approx(32.0));
  REQUIRE(back->targets.size() == 1);
  CHECK(back->targets[0].kind == place_kind::osm_spot);
  CHECK(back->targets[0].way_bearing_deg == doctest::Approx(45.0));
  CHECK(back->used_ids == plan.used_ids);
  CHECK(back->scenario_ids == plan.scenario_ids);
  CHECK_FALSE(plan_from_json_cai("{\"format\": 7}", error).has_value());
}

TEST_CASE("generate: a Medevac mission from Generate to its last leg, legs built in flight")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_saves");
  mx::util::status_board_cai board;
  generated_session_cai      session({ medevac_places_cai() }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());

  generate_choices choices;
  choices.type        = mission_type::medevac;
  choices.scenario_id = "main_road";   // one call: pick-up, hospital, back to base
  choices.plane_type  = "helos";
  choices.legs        = legs_plan::after_each;
  choices.seed        = 42;
  place start         = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  start.name          = "Home Field";
  start.icao          = "AAA1";
  REQUIRE(session.begin_cai(choices, start));
  CHECK(session.phase_cai() == generate_phase::building_first);
  REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  REQUIRE(session.mission_cai() != nullptr);
  CHECK(session.plan_cai().leg_count == 3);
  REQUIRE(session.mission_cai()->flight_plan.legs.size() == 1);
  CHECK(session.mission_cai()->flight_plan.legs[0].title->rfind("Pick up", 0) == 0);
  CHECK_FALSE(session.mission_cai()->flight_plan.legs[0].instances.empty());   // the accident scene
  CHECK(std::filesystem::exists(session.mission_file_cai()));
  CHECK(std::filesystem::exists(std::filesystem::path(session.mission_file_cai()).replace_extension(k_generate_plan_extension)));
  CHECK(session.mission_file_cai().filename() == k_generated_mission_file);
  CHECK(session.mission_cai()->briefer->text.lines[0].rfind("Main road crash", 0) == 0);

  // fly it
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  mx::engine::mission_runner_cai runner(*session.mission_cai(), sim);
  session.flight_started_cai(runner);
  CHECK(runner.more_legs_coming_cai());
  runner.start_cai();
  const auto first = session.plan_cai().targets[0];

  // land at the pick-up: leg 1 done; the runner waits; "Getting your next call..." until it is built
  fly_generated_cai(sim, runner, &session, first.lat, first.lon, 12, true);
  CHECK(runner.legs_cai()[0].state == mx::engine::leg_state::success);
  REQUIRE(settle_cai(session, &runner));
  REQUIRE(runner.mission_cai().flight_plan.legs.size() == 2);
  // build 88: the countdown after the pick-up (loading the patient); Next skips it
  REQUIRE(runner.countdown_cai().has_value());
  CHECK(runner.countdown_cai()->text == "Loading the patient");
  CHECK(runner.countdown_cai()->total_sec == doctest::Approx(k_pickup_countdown_sec));
  CHECK(runner.active_leg_cai() == nullptr);
  runner.skip_countdown_cai();
  CHECK_FALSE(runner.countdown_cai().has_value());
  REQUIRE(runner.active_leg_cai() != nullptr);
  CHECK(runner.active_leg_cai()->id == "leg_02");
  CHECK(session.plan_cai().targets[1].kind == place_kind::hospital);

  // the hospital, then back to base: the last leg ends the mission
  const auto hospital = session.plan_cai().targets[1];
  fly_generated_cai(sim, runner, &session, hospital.lat, hospital.lon, 12, true);
  REQUIRE(settle_cai(session, &runner));
  REQUIRE(runner.mission_cai().flight_plan.legs.size() == 3);
  CHECK(session.plan_cai().targets[2].kind == place_kind::start_point);
  CHECK_FALSE(runner.more_legs_coming_cai());
  fly_generated_cai(sim, runner, &session, start.lat, start.lon, 12, true);
  CHECK(runner.state_cai() == mx::engine::run_state::success);

  // the saved mission has all three legs and passes the checks
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  const auto loaded = mx::mission::io::load_mission_cai(session.mission_file_cai(), checker);
  CHECK_FALSE(loaded.report.has_errors());
  CHECK(loaded.data.flight_plan.legs.size() == 3);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

TEST_CASE("generate: in flight, the next leg is built before the target; a checkpoint resumes")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_prefetch");
  mx::util::status_board_cai board;
  generated_session_cai      session({ medevac_places_cai() }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id   = "main_road";
  choices.plane_type    = "helos";
  choices.legs          = legs_plan::on_the_way;
  choices.seed          = 7;
  const place start     = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  REQUIRE(session.begin_cai(choices, start));
  REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);

  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  mx::engine::mission_runner_cai runner(*session.mission_cai(), sim);
  session.flight_started_cai(runner);
  runner.start_cai();
  const auto first = session.plan_cai().targets[0];
  // far from the target: nothing yet; 3 nm away (inside 5 nm): leg 2 is built, hidden
  fly_generated_cai(sim, runner, &session, 32.0, 35.0, 1, false);
  CHECK_FALSE(session.building_cai());
  CHECK(runner.mission_cai().flight_plan.legs.size() == 1);
  fly_generated_cai(sim, runner, &session, first.lat, first.lon - 0.055, 1, false);
  REQUIRE(settle_cai(session, &runner));
  REQUIRE(runner.mission_cai().flight_plan.legs.size() == 2);
  CHECK_FALSE(runner.mission_cai().flight_plan.legs[1].hidden.value_or(false));   // dynamic: shown once built
  CHECK(runner.active_leg_cai()->id == "leg_01");   // still flying leg 1

  // a checkpoint now; a new runner from the saved file goes on building after a resume
  const auto saved = runner.checkpoint_cai();
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  const auto loaded = mx::mission::io::load_mission_cai(session.mission_file_cai(), checker);
  REQUIRE(loaded.data.flight_plan.legs.size() == 2);
  mx::engine::mission_runner_cai restored(loaded.data, sim);
  restored.restore_cai(saved);
  generated_session_cai resumed({ medevac_places_cai() }, board, {}, saves);
  resumed.set_scenario_data_cai(&medevac_data_cai());
  REQUIRE(resumed.resume_cai(session.mission_file_cai(), restored));
  CHECK(resumed.phase_cai() == generate_phase::flying);
  CHECK(resumed.plan_cai().targets.size() == 2);
  CHECK(restored.more_legs_coming_cai());
  CHECK_FALSE(resumed.resume_cai(saves / "no_such" / "mission.json", restored));

  // the flight ends (another runner): the session stops following it
  session.update_cai(nullptr);
  CHECK(session.phase_cai() == generate_phase::idle);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

// ======================================================================================
// build 86: the full flight plan, skipped legs, the air start, "End now", the start
// ======================================================================================

TEST_CASE("generate: the full flight plan: every leg at Generate, revealed one at a time")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_full");
  mx::util::status_board_cai board;
  generated_session_cai      session({ medevac_places_cai() }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;   // legs: full (the default)
  choices.scenario_id          = "main_road";
  choices.plane_type           = "helos";
  choices.reveal_one_at_a_time = true;
  choices.seed                 = 5;
  // 110: the Advanced settings, resolved (the mission keeps them)
  choices.start_time = mx::mission::mission_info::start_time_info{};
  choices.start_time->day_of_year = 60;
  choices.start_time->hour        = 7;
  choices.start_time->minute      = 45;
  choices.payload_kg = 170.0;
  choices.fuel_kg    = 250.0;
  CHECK(choices.legs == legs_plan::full);
  place start = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  REQUIRE(session.begin_cai(choices, start));
  CHECK(session.building_text_cai().find("Building leg 1 of about 3") != std::string::npos);
  REQUIRE(settle_cai(session, nullptr));
  // settle_cai stops after one leg: the full plan goes on to the next ones
  for (int round = 0; round < 10 && session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  const auto& legs = session.mission_cai()->flight_plan.legs;
  REQUIRE(legs.size() == 3);
  REQUIRE(session.mission_cai()->info.start_time.has_value());   // 110
  CHECK(session.mission_cai()->info.start_time->day_of_year == 60);
  CHECK(session.mission_cai()->start.payload_kg.value_or(0.0) == doctest::Approx(170.0));
  CHECK(session.mission_cai()->start.fuel_kg.value_or(0.0) == doctest::Approx(250.0));
  CHECK_FALSE(legs[0].hidden.value_or(false));
  CHECK(legs[1].hidden == true);
  CHECK(legs[2].hidden == true);
  CHECK(session.plan_cai().skipped.empty());

  // flown: nothing is built in flight; the runner ends at the last leg
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  mx::engine::mission_runner_cai runner(*session.mission_cai(), sim);
  session.flight_started_cai(runner);
  CHECK_FALSE(runner.more_legs_coming_cai());
  runner.start_cai();
  // 102 fix8: long enough for the countdown after the pick-up (40 s in a Release build, 10 s in Debug)
  const double stay_sec = std::max(12.0, k_pickup_countdown_sec + 2.0);
  for (const auto& target : session.plan_cai().targets)
    fly_generated_cai(sim, runner, &session, target.lat, target.lon, stay_sec, true);
  CHECK_FALSE(session.building_cai());
  CHECK(runner.state_cai() == mx::engine::run_state::success);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

TEST_CASE("generate: a call with no pick-up place is skipped whole and listed")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_skip");
  mx::util::status_board_cai board;
  // one spot only: the second call of a busy shift finds no pick-up
  auto places = std::make_shared<fixed_place_source_cai>(
    "one spot", std::vector<place>{ make_place_cai(place_kind::osm_spot, "spot_1", 32.0, 35.15), make_place_cai(place_kind::hospital, "hosp_1", 32.1, 35.0) });
  generated_session_cai session({ places }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id = "busy_shift";   // 2 or 3 calls
  choices.plane_type  = "helos";
  choices.seed        = 3;
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  for (int round = 0; round < 12 && session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  const auto& plan = session.plan_cai();
  CHECK(plan.calls >= 2);
  REQUIRE(plan.targets.size() == 3);   // pick-up, hospital, back to base
  CHECK(plan.targets[2].kind == place_kind::start_point);
  CHECK(static_cast<int>(plan.skipped.size()) == plan.calls - 1);
  CHECK(plan.skipped.front().find("Call 2 skipped") != std::string::npos);

  // nothing at all: Generate fails with the reason
  generated_session_cai empty_session({ std::make_shared<fixed_place_source_cai>("none", std::vector<place>{}) }, board, {}, saves);
  empty_session.set_scenario_data_cai(&medevac_data_cai());
  REQUIRE(empty_session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  for (int round = 0; round < 12 && empty_session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(empty_session, nullptr));
  CHECK(empty_session.phase_cai() == generate_phase::failed);
  CHECK_FALSE(empty_session.failure_cai().empty());

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

namespace
{
// build 88: a source that never answers (as Overpass on a busy day)
class silent_source_cai final : public place_source_cai
{
public:
  [[nodiscard]] std::string name_cai() const override { return "Overpass (OpenStreetMap)"; }
  [[nodiscard]] bool        serves_cai(place_kind kind) const override { return kind == place_kind::osm_spot || kind == place_kind::hospital; }
  source_result             find_cai(const place_query&, const cancel_check&) override
  {
    source_result result;
    result.error = "did not answer (overpass-api.de: 504)";
    return result;
  }
};
} // namespace

// build 88: the review's note, the status bar, the airport pick-up, "Build again from this leg"
TEST_CASE("generate: Overpass failed: an airport pick-up, a note, a warning, build again")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_rebuild");
  mx::util::status_board_cai board;
  auto pads = std::make_shared<fixed_place_source_cai>(
    "pads", std::vector<place>{ make_place_cai(place_kind::helipad, "pad_1", 32.0, 35.15), make_place_cai(place_kind::helipad, "pad_2", 32.05, 35.15),
                                make_place_cai(place_kind::heliport, "port_1", 32.1, 35.0) });
  generated_session_cai session({ std::make_shared<silent_source_cai>(), pads }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id = "main_road";
  choices.plane_type  = "helos";
  choices.seed        = 11;
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  for (int round = 0; round < 12 && session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  const auto& plan = session.plan_cai();
  REQUIRE(plan.targets.size() == 3);
  REQUIRE(plan.notes.size() == 3);
  CHECK(plan.targets[0].kind == place_kind::helipad);
  CHECK(plan.notes[0].find("did not answer") != std::string::npos);
  CHECK(plan.notes[0].find("An airport helipad was used instead") != std::string::npos);
  CHECK(plan.target_steps == std::vector<int>{ 0, 1, 2 });
  const auto history = board.history_cai();
  CHECK(std::any_of(history.begin(), history.end(), [](const auto& line) {
    return line.kind == mx::util::status_kind::warning && line.text.find("Leg 1 (") != std::string::npos && line.text.find("did not answer") != std::string::npos;
  }));

  // the airport pick-up: the ambulance only, its own message; the target markers are there
  const auto& pickup = session.mission_cai()->flight_plan.legs[0];
  CHECK_FALSE(pickup.instances.empty());
  CHECK(pickup.instances.size() < 6);
  const auto& messages = session.mission_cai()->messages;
  const auto  start_message = std::find_if(messages.begin(), messages.end(), [](const auto& message) { return message.id == "leg_01_start"; });
  REQUIRE(start_message != messages.end());
  CHECK(start_message->text.lines[0].find("ambulance") != std::string::npos);
  const auto& objects = session.mission_cai()->objects;
  CHECK(std::any_of(objects.begin(), objects.end(), [](const auto& object) { return object.id == mx::mission::k_default_marker_object; }));
  CHECK(std::any_of(objects.begin(), objects.end(), [](const auto& object) { return object.id == mx::mission::k_default_ring_object; }));

  // build again from leg 1: everything after it too; a new draw
  CHECK(session.can_rebuild_cai());
  CHECK_FALSE(session.rebuild_from_cai(7));
  REQUIRE(session.rebuild_from_cai(0));
  CHECK(session.phase_cai() == generate_phase::building_first);
  for (int round = 0; round < 12 && session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  CHECK(session.plan_cai().reroll == 1);
  CHECK(session.plan_cai().targets.size() == 3);
  CHECK(session.mission_cai()->flight_plan.legs.size() == 3);
  CHECK(session.mission_cai()->messages.size() == messages.size());

  // the plan file keeps the notes and steps
  std::string error_text;
  const auto  again = plan_from_json_cai(plan_to_json_cai(session.plan_cai()), error_text);
  REQUIRE(again);
  CHECK(again->notes == session.plan_cai().notes);
  CHECK(again->target_steps == session.plan_cai().target_steps);
  CHECK(again->reroll == 1);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

// build 88: in flight (dynamic), a leg with no good place: the deck asks; the worst case is End here
TEST_CASE("generate: in flight, the deck asks when the next leg has no good place")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_offer");
  mx::util::status_board_cai board;
  // a pick-up spot, no hospital, no heliport: the hospital step can only fall back to the start
  auto places = std::make_shared<fixed_place_source_cai>("one spot", std::vector<place>{ make_place_cai(place_kind::osm_spot, "spot_1", 32.0, 35.15) });
  generated_session_cai session({ places }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id = "main_road";
  choices.plane_type  = "helos";
  choices.legs        = legs_plan::after_each;
  choices.seed        = 5;
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  CHECK(session.can_rebuild_cai());

  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  mx::engine::mission_runner_cai runner(*session.mission_cai(), sim);
  session.flight_started_cai(runner);
  CHECK_FALSE(session.can_rebuild_cai());
  runner.start_cai();
  const auto first = session.plan_cai().targets[0];
  fly_generated_cai(sim, runner, &session, first.lat, first.lon, 12, true);
  REQUIRE(settle_cai(session, &runner));
  REQUIRE(session.offer_cai().has_value());
  const auto& options = session.offer_cai()->options;
  CHECK(options.front() == leg_choice::use_found);
  CHECK(options.back() == leg_choice::end_here);
  CHECK(std::find(options.begin(), options.end(), leg_choice::try_farther) == options.end());   // a hospital: the nearest
  CHECK(std::find(options.begin(), options.end(), leg_choice::back_to_base) != options.end());
  CHECK(runner.mission_cai().flight_plan.legs.size() == 1);   // nothing added while asking
  CHECK(runner.more_legs_coming_cai());

  // try again: still nothing better: asked again
  session.choose_cai(leg_choice::try_again);
  REQUIRE(settle_cai(session, &runner));
  REQUIRE(session.offer_cai().has_value());
  CHECK(session.plan_cai().reroll == 1);

  // end here: the mission ends as "ended early"
  session.choose_cai(leg_choice::end_here);
  CHECK_FALSE(session.offer_cai().has_value());
  CHECK(runner.state_cai() == mx::engine::run_state::ended_early);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

TEST_CASE("generate: an air start goes home to a heliport near the start, or ends there")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_air");
  mx::util::status_board_cai board;
  auto places = medevac_places_cai();
  auto heliport = std::make_shared<fixed_place_source_cai>("heliports", std::vector<place>{ make_place_cai(place_kind::heliport, "hel_home", 31.95, 35.0) });
  generated_session_cai session({ places, heliport }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id = "main_road";
  choices.plane_type  = "helos";
  choices.seed        = 9;
  place in_air        = make_place_cai(place_kind::start_point, "start", 32.0, 35.0);
  REQUIRE(session.begin_cai(choices, in_air, true));
  for (int round = 0; round < 10 && session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  REQUIRE(session.plan_cai().targets.size() == 3);
  CHECK(session.plan_cai().targets[2].id == "hel_home");   // not "back to start"
  CHECK(session.mission_cai()->briefer->text.lines[0].find("You start in the air") != std::string::npos);

  // no heliport or airport near: the flight ends at the hospital, and the review says why
  generated_session_cai ends_session({ places }, board, {}, saves);
  ends_session.set_scenario_data_cai(&medevac_data_cai());
  REQUIRE(ends_session.begin_cai(choices, in_air, true));
  for (int round = 0; round < 10 && ends_session.phase_cai() == generate_phase::building_first; ++round)
    REQUIRE(settle_cai(ends_session, nullptr));
  REQUIRE(ends_session.phase_cai() == generate_phase::ready);
  CHECK(ends_session.plan_cai().targets.size() == 2);
  REQUIRE(ends_session.plan_cai().skipped.size() == 1);
  CHECK(ends_session.plan_cai().skipped[0].find("The flight ends at the last leg") != std::string::npos);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

TEST_CASE("generate: End now ends the mission as \"ended early\"")
{
  clear_query_text_overrides_cai();
  const auto                 saves = fresh_folder_cai("mx_test_generated_end_now");
  mx::util::status_board_cai board;
  generated_session_cai      session({ medevac_places_cai() }, board, {}, saves);
  session.set_scenario_data_cai(&medevac_data_cai());
  generate_choices choices;
  choices.scenario_id = "main_road";
  choices.plane_type  = "helos";
  choices.legs        = legs_plan::after_each;
  choices.seed        = 4;
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 35.0, 100, 300, 90, 50, false };
  mx::engine::mission_runner_cai runner(*session.mission_cai(), sim);
  session.flight_started_cai(runner);
  runner.start_cai();
  CHECK(session.follows_cai(&runner));
  session.end_now_cai();
  CHECK(runner.state_cai() == mx::engine::run_state::ended_early);
  CHECK(std::string(mx::engine::run_state_name_cai(runner.state_cai())) == "ended early");
  CHECK(runner.legs_cai()[0].state == mx::engine::leg_state::skipped);
  // a checkpoint keeps the result
  const auto saved = runner.checkpoint_cai();
  mx::engine::mission_runner_cai again(runner.mission_cai(), sim);
  again.restore_cai(saved);
  CHECK(again.state_cai() == mx::engine::run_state::ended_early);

  std::error_code error;
  std::filesystem::remove_all(saves, error);
}

TEST_CASE("generate: the start: where the plane is, a ramp here, a chosen airport")
{
  mx::db::database db;
  build_generate_db_cai(db);
  mx::db::xp_queries_cai queries(&db);
  std::mt19937           rng(1);
  mx::sim::plane_state   plane{};
  plane.lat       = 32.0;
  plane.lon       = 35.0;
  plane.on_ground = true;

  // at AAA1 on the ground: named after it
  auto result = find_start_cai(queries, start_kind::plane_position, plane, mx::db::plane_category::helos, "", rng);
  REQUIRE(result.start.has_value());
  CHECK_FALSE(result.air);
  CHECK(result.start->icao == "AAA1");
  CHECK(result.text == "AAA1 Home Field");
  CHECK_FALSE(plane_needs_move_cai(plane, *result.start, result.air));   // the plane is there: not moved now
  CHECK(result.start->heading_deg.has_value());   // 112 fix1: on the ground the heading is kept (moved back later)
  // in the air: an air start, "your position"
  plane.on_ground = false;
  result          = find_start_cai(queries, start_kind::plane_position, plane, std::nullopt, "", rng);
  CHECK(result.air);
  CHECK_FALSE(result.start->heading_deg.has_value());   // 112 fix1: in the air: where the plane is
  CHECK(result.text == "your position (in the air)");
  plane.on_ground = true;

  // a ramp here: AAA1's helipad for a helicopter, with a heading
  result = find_start_cai(queries, start_kind::ramp_here, plane, mx::db::plane_category::helos, "", rng);
  REQUIRE(result.start.has_value());
  CHECK(result.start->icao == "AAA1");
  CHECK(result.start->heading_deg.has_value());
  // a chosen airport far away: the plane must be moved there
  result = find_start_cai(queries, start_kind::chosen_airport, plane, mx::db::plane_category::props, "aaa2", rng);
  REQUIRE(result.start.has_value());
  CHECK(result.start->icao == "AAA2");
  CHECK(result.text.rfind("AAA2 Far Field", 0) == 0);
  if (result.start->heading_deg)
    CHECK(plane_needs_move_cai(plane, *result.start, false));
  CHECK_FALSE(find_start_cai(queries, start_kind::chosen_airport, plane, std::nullopt, "ZZZZ", rng).start.has_value());
  CHECK_FALSE(find_start_cai(queries, start_kind::chosen_airport, plane, std::nullopt, "", rng).error.empty());

  // no database: only "where the plane is"
  mx::db::xp_queries_cai none;
  CHECK(find_start_cai(none, start_kind::plane_position, plane, std::nullopt, "", rng).text == "your position");
  CHECK_FALSE(find_start_cai(none, start_kind::ramp_here, plane, std::nullopt, "", rng).error.empty());
  CHECK(start_kind_from_key_cai(start_kind_key_cai(start_kind::chosen_airport)) == start_kind::chosen_airport);
}

TEST_CASE("generate: the Medevac template is in assets/templates; custom_ first (102 fix19, 107)")
{
  CHECK(std::string(k_medevac_data_file) == "templates/medevac.json");
  CHECK(std::filesystem::is_regular_file(std::filesystem::path(MX_SOURCE_DIR) / "assets" / k_medevac_data_file));
  CHECK_FALSE(std::filesystem::exists(std::filesystem::path(MX_SOURCE_DIR) / "assets" / "generate"));

  const auto root     = fresh_folder_cai("mx_test_templates_rename");
  const auto new_file = root / "templates" / "medevac.json";
  const auto old_file = root / "generate" / "custom_medevac.json";
  std::filesystem::create_directories(new_file.parent_path());
  std::filesystem::create_directories(old_file.parent_path());
  std::filesystem::copy_file(std::filesystem::path(MX_SOURCE_DIR) / "assets" / k_medevac_data_file, new_file);
  {
    std::ofstream custom(old_file);   // 107: the old folder is not read any more
    custom << "{}";
  }
  CHECK(scenario_data_file_cai(new_file) == new_file);
  {
    std::ofstream custom(new_file.parent_path() / "custom_medevac.json");
    custom << "{}";
  }
  CHECK(scenario_data_file_cai(new_file) == new_file.parent_path() / "custom_medevac.json");
  std::error_code remove_error;
  std::filesystem::remove_all(root, remove_error);
}

TEST_CASE("generate: custom_medevac.json wins over medevac.json (build 86 fix2)")
{
  const auto folder = fresh_folder_cai("mx_test_custom_data");
  const auto plain  = folder / "medevac.json";
  std::filesystem::copy_file(std::filesystem::path(MX_SOURCE_DIR) / "assets" / k_medevac_data_file, plain);
  CHECK(scenario_data_file_cai(plain) == plain);
  std::string error;
  auto        data = load_scenario_data_cai(scenario_data_file_cai(plain), error);
  REQUIRE(data.has_value());
  CHECK(data->source_name == "medevac.json");

  // the user's own copy, with one scenario only
  {
    std::ofstream custom(folder / "custom_medevac.json");
    custom << R"({"format": 1, "scenarios": [{"id": "my_own", "title": "My own call", "weight": 5, "story": "Mine.",
                 "pickup": {"way": "road", "filter": "", "scenes": []}}]})";
  }
  CHECK(scenario_data_file_cai(plain) == folder / "custom_medevac.json");
  data = load_scenario_data_cai(scenario_data_file_cai(plain), error);
  REQUIRE(data.has_value());
  CHECK(data->source_name == "custom_medevac.json");
  REQUIRE(data->scenarios.size() == 1);
  CHECK(data->scenarios[0].id == "my_own");

  std::error_code remove_error;
  std::filesystem::remove_all(folder, remove_error);
}

TEST_CASE("generate: one slot, a checkpoint keeps its own copy, a mission pack copy (build 86 fix4)")
{
  clear_query_text_overrides_cai();
  const auto                 missions = fresh_folder_cai("mx_test_generated_slot");
  const auto                 saves    = missions / "saves";
  mx::util::status_board_cai board;
  generated_session_cai      session({ medevac_places_cai() }, board, {}, missions / "unused");
  session.set_scenario_data_cai(&medevac_data_cai());
  session.set_output_folder_cai(missions / k_generated_folder);
  generate_choices choices;
  choices.scenario_id = "main_road";
  choices.legs        = legs_plan::after_each;
  choices.seed        = 12;
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  REQUIRE(settle_cai(session, nullptr));
  REQUIRE(session.phase_cai() == generate_phase::ready);
  const auto slot = missions / "random" / "mission" / "generated.json";
  CHECK(session.mission_file_cai() == slot);
  CHECK(std::filesystem::exists(slot));
  CHECK(std::filesystem::exists(missions / "random" / "mission" / "generated.plan"));

  // flown and saved: the checkpoint points at its own copy (mission + plan)
  mx::sim::fake_sim_cai          sim;
  mx::engine::flight_session_cai flight(sim);
  flight.start_cai(*session.mission_cai(), mx::mission::io::pack_folder_cai(slot), false, slot);
  REQUIRE(flight.runner_cai() != nullptr);
  session.flight_started_cai(*flight.runner_cai());
  std::filesystem::create_directories(saves);
  std::string error;
  const auto  checkpoint_path = flight.save_checkpoint_cai(saves, nullptr, error);
  REQUIRE_MESSAGE(!checkpoint_path.empty(), error);
  mx::engine::checkpoint_file checkpoint;
  REQUIRE(mx::engine::load_checkpoint_cai(checkpoint_path, checkpoint, error));
  const auto copied = mx::util::from_utf8_cai(checkpoint.mission_file);
  CHECK(copied.parent_path() == checkpoint_path.parent_path() / checkpoint_path.stem());   // 102 fix4: <saves>/<id>/slot1/
  CHECK(std::filesystem::exists(copied));
  CHECK(std::filesystem::exists(std::filesystem::path(copied).replace_extension(".plan")));

  // the next Generate replaces the slot; the checkpoint's copy still resumes
  session.update_cai(nullptr);
  REQUIRE(session.begin_cai(choices, make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0)));
  REQUIRE(settle_cai(session, nullptr));
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  const auto loaded = mx::mission::io::load_mission_cai(copied, checker);
  REQUIRE(loaded.parsed);
  mx::engine::mission_runner_cai restored(loaded.data, sim);
  restored.restore_cai(checkpoint.runner);
  generated_session_cai resumed({ medevac_places_cai() }, board, {}, missions / "unused");
  CHECK(resumed.resume_cai(copied, restored));

  // kept as its own mission pack: a new folder each time, in the v4 pack layout
  const auto first_pack = session.save_as_pack_cai(missions, error);
  REQUIRE_MESSAGE(!first_pack.empty(), error);
  CHECK(first_pack == mx::mission::io::pack_mission_file_cai(first_pack.parent_path().parent_path()));
  const auto second_pack = session.save_as_pack_cai(missions, error);
  REQUIRE(!second_pack.empty());
  CHECK(second_pack != first_pack);
  CHECK(mx::util::to_utf8_cai(second_pack.parent_path().parent_path().filename()).find("_2") != std::string::npos);

  std::error_code remove_error;
  std::filesystem::remove_all(missions, remove_error);
}

// build 92: the ramp a generated leg parks at; it is kept in the mission file
TEST_CASE("generate: the leg's ramp to park at (build 92)")
{
  airport_features features;
  auto             lmbda_row = [](std::int64_t airport, const char* name, double lat, double lon, const char* planes, const char* operation) {
    mx::db::ramp_row row;
    row.airport_id     = airport;
    row.name           = name;
    row.lat            = lat;
    row.lon            = lon;
    row.for_planes     = planes;
    row.operation_type = operation;
    return row;
  };
  features.ramp_rows = { lmbda_row(1, "GA 1", 32.001, 34.8, "|props|", "general_aviation"), lmbda_row(1, "Gate 5", 32.002, 34.8, "|jets|heavy|", "airline"),
                         lmbda_row(2, "Next door", 32.02, 34.8, "|props|", "general_aviation") };
  place airport;
  airport.kind = place_kind::airport;
  airport.icao = "LLHA";
  airport.lat  = 32.0;
  airport.lon  = 34.8;
  mx::map::ramp_wish wish;
  wish.category = mx::db::plane_category::props;
  std::string why;
  auto        park = park_for_target_cai(airport, features, wish, 3u, why);
  REQUIRE(park.has_value());
  CHECK(park->name == "GA 1");   // not the other airport's ramp, not the jet gate
  CHECK(why.find("GA 1") != std::string::npos);
  wish.category = mx::db::plane_category::airliner;
  wish.use      = mx::map::default_ramp_use_cai(wish.category);
  park          = park_for_target_cai(airport, features, wish, 3u, why);
  REQUIRE(park.has_value());
  CHECK(park->name == "Gate 5");

  // back to a ramp start: that ramp
  place start;
  start.kind        = place_kind::start_point;
  start.lat         = 32.5;
  start.lon         = 35.0;
  start.heading_deg = 270.0;
  start.detail      = "H1";
  park              = park_for_target_cai(start, features, wish, 3u, why);
  REQUIRE(park.has_value());
  CHECK(park->name == "H1");
  CHECK(park->lat == doctest::Approx(32.5));
  // not at an airport: none
  place spot;
  spot.kind = place_kind::osm_spot;
  CHECK_FALSE(park_for_target_cai(spot, features, wish, 3u, why).has_value());

  // generated (or made from a template) missions only
  mx::mission::mission made;
  made.info.id = "generated_medevac_20261226";
  CHECK(mission_is_generated_cai(made));
  made.info.id       = "my_mission";
  CHECK_FALSE(mission_is_generated_cai(made));
  made.info.based_on = "ga_explore";
  CHECK(mission_is_generated_cai(made));
  made.info.based_on = "a real event";
  CHECK_FALSE(mission_is_generated_cai(made));

  // the file keeps it (the schema knows "park")
  mx::mission::mission with_park;
  with_park.info.id    = "generated_ga_explore";
  with_park.info.title = "Park test";
  mx::mission::leg leg;
  leg.id = "leg_01";
  mx::mission::task task;
  task.id = "leg_01_arrive";
  mx::mission::task_location on_ground;
  mx::mission::area_circle   circle;
  mx::mission::center_ref    centre;
  centre.at          = mx::mission::point{ 32.0, 34.8, {}, {} };
  circle.center      = centre;
  circle.radius_m    = 500.0;
  on_ground.where.shape = circle;
  task.kind          = on_ground;
  leg.tasks.push_back(task);
  leg.target.task    = task.id;
  mx::mission::park_spot spot_park;
  spot_park.lat         = 32.001;
  spot_park.lon         = 34.8;
  spot_park.heading_deg = 90.0;
  spot_park.name        = "GA 1";
  leg.target.park       = spot_park;
  with_park.flight_plan.legs.push_back(leg);
  const auto                          doc = mx::mission::io::write_mission_cai(with_park);
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  mx::mission::io::load_report report;
  CHECK(checker.validate_cai(doc, report));
  for (const auto& found : report.results)
    if (found.level == mx::mission::io::severity::error)
      FAIL_CHECK(found.path << ": " << found.text);
  mx::mission::mission read_back;
  mx::mission::io::load_report read_report;
  CHECK(mx::mission::io::read_mission_cai(doc, read_back, read_report));
  REQUIRE(read_back.flight_plan.legs.size() == 1);
  REQUIRE(read_back.flight_plan.legs[0].target.park.has_value());
  CHECK(read_back.flight_plan.legs[0].target.park->name == "GA 1");
  CHECK(read_back.flight_plan.legs[0].target.park->heading_deg.value_or(0.0) == doctest::Approx(90.0));
}

// build 93: the route's shape: a weighted pick by direction, the loop's side, not near an earlier stop
TEST_CASE("generate: route shape weights (build 93)")
{
  // flying north into (32, 34.8): the way back is south (180)
  place_query query;
  query.kind              = place_kind::airport;
  query.from_lat          = 32.0;
  query.from_lon          = 34.8;
  query.min_nm            = 20.0;
  query.max_nm            = 60.0;
  query.avoid_bearing_deg = 180.0;
  std::vector<place> candidates;
  auto lmbda_at = [&](const char* id, double bearing_deg) {
    place made;
    made.id   = id;
    made.kind = place_kind::airport;
    const auto point = mx::engine::destination_cai({ 32.0, 34.8 }, bearing_deg, 40.0 * mx::engine::k_m_per_nm);
    made.lat = point.lat;
    made.lon = point.lon;
    candidates.push_back(made);
  };
  lmbda_at("north", 5.0);     // straight
  lmbda_at("east", 80.0);     // turn right
  lmbda_at("west", 280.0);    // turn left
  lmbda_at("south", 185.0);   // back

  int side = 0;
  CHECK(route_part_cai(0.0, 10.0, side) == 0);
  CHECK(route_part_cai(0.0, 90.0, side) == 1);
  CHECK(side == 1);
  CHECK(route_part_cai(0.0, 270.0, side) == 1);
  CHECK(side == -1);
  CHECK(route_part_cai(0.0, 170.0, side) == 2);

  auto lmbda_counts = [&](const place_query& asked, int draws) {
    std::map<std::string, int> counts;
    std::mt19937               rng(42);
    for (int draw = 0; draw < draws; ++draw)
      if (const auto pick = pick_place_cai(candidates, asked, rng); pick.chosen)
        ++counts[pick.chosen->id];
    return counts;
  };
  // wander: 25 / 70 / 5 (the turn's share split between east and west)
  query.weights = route_weights_for_cai(route_shape::wander, {});
  auto counts   = lmbda_counts(query, 4000);
  CHECK(counts["north"] == doctest::Approx(1000).epsilon(0.15));
  CHECK(counts["east"] + counts["west"] == doctest::Approx(2800).epsilon(0.1));
  CHECK(counts["south"] == doctest::Approx(200).epsilon(0.4));
  // custom: never back (0) while anything else is there
  query.weights = route_weights_for_cai(route_shape::custom, { 50, 50, 0 });
  counts        = lmbda_counts(query, 500);
  CHECK(counts["south"] == 0);
  // the loop's side: right turns only (soft: straight / back keep their share)
  query.weights   = route_weights_for_cai(route_shape::loop, {});
  query.turn_side = 1;
  counts          = lmbda_counts(query, 500);
  CHECK(counts["west"] == 0);
  CHECK(counts["east"] > 300);
  query.turn_side = 0;
  // only a weight-0 part has places: still one of them (soft)
  query.weights = route_weights_for_cai(route_shape::custom, { 0, 0, 10 });
  std::mt19937 rng(7);
  auto         pick = pick_place_cai({ candidates[0] }, query, rng);
  REQUIRE(pick.chosen.has_value());
  CHECK(pick.chosen->id == "north");
  CHECK(pick.direction == "straight");

  // not near an earlier stop (soft)
  query.weights        = route_weights_for_cai(route_shape::wander, {});
  query.keep_away_nm   = 10.0;
  query.keep_away_from = { { candidates[1].lat, candidates[1].lon } };   // "east" was visited nearby
  counts               = lmbda_counts(query, 300);
  CHECK(counts["east"] == 0);
  query.keep_away_from = { { candidates[0].lat, candidates[0].lon }, { candidates[1].lat, candidates[1].lon }, { candidates[2].lat, candidates[2].lon },
                           { candidates[3].lat, candidates[3].lon } };
  pick = pick_place_cai(candidates, query, rng);
  CHECK(pick.chosen.has_value());   // all near: the rule is dropped
  CHECK(pick.keep_away_ignored);

  // the loop's side from the route so far: start -> north -> east = a right turn
  place start;
  start.lat = 31.5;
  start.lon = 34.8;
  place first;
  first.lat = 32.0;
  first.lon = 34.8;
  CHECK(loop_turn_side_cai(start, { first }) == 0);
  CHECK(loop_turn_side_cai(start, { first, candidates[1] }) == 1);
  CHECK(loop_turn_side_cai(start, { first, candidates[2] }) == -1);
  // the keys and the plan keep the shape
  CHECK(route_shape_from_key_cai("straight_on") == route_shape::straight_on);
  CHECK_FALSE(route_shape_from_key_cai("zigzag").has_value());
  generate_plan plan;
  plan.choices.type           = mission_type::ga_explore;
  plan.choices.shape          = route_shape::custom;
  plan.choices.custom_weights = { 10, 20, 30 };
  std::string error;
  const auto  back = plan_from_json_cai(plan_to_json_cai(plan), error);
  REQUIRE(back.has_value());
  CHECK(back->choices.shape == route_shape::custom);
  CHECK(back->choices.custom_weights.back == 30);
}

// build 94: airports by size, landings by plane, longer legs for jets
TEST_CASE("generate: airport sizes and landings by plane (build 94)")
{
  CHECK(airport_size_for_cai(900, 0, 0) == airport_size::small);
  CHECK(airport_size_for_cai(1600, 1600, 0) == airport_size::medium);
  CHECK(airport_size_for_cai(1400, 1400, 4) == airport_size::medium);   // airliner ramps, a short runway
  CHECK(airport_size_for_cai(2000, 2000, 6) == airport_size::large);
  CHECK(airport_size_for_cai(3000, 3000, 0) == airport_size::large);
  CHECK_FALSE(airport_size_weights_cai(mx::db::plane_category::helos).has_value());
  CHECK(airport_size_weights_cai(mx::db::plane_category::props)->large == 5);
  CHECK(airport_size_weights_cai(mx::db::plane_category::jets)->small == 0);

  // the pick by size: GA mostly small, large rarely; a size with none gives its share away
  place_query query;
  query.kind     = place_kind::airport;
  query.from_lat = 32.0;
  query.from_lon = 34.8;
  query.min_nm   = 20.0;
  query.max_nm   = 60.0;
  query.sizes    = airport_size_weights_cai(mx::db::plane_category::props);
  std::vector<place> candidates;
  auto lmbda_at = [&](const char* id, double bearing_deg, airport_size size) {
    place made;
    made.id          = id;
    made.kind        = place_kind::airport;
    made.size        = size;
    const auto point = mx::engine::destination_cai({ 32.0, 34.8 }, bearing_deg, 40.0 * mx::engine::k_m_per_nm);
    made.lat         = point.lat;
    made.lon         = point.lon;
    candidates.push_back(made);
  };
  lmbda_at("small", 10.0, airport_size::small);
  lmbda_at("medium", 100.0, airport_size::medium);
  lmbda_at("large", 200.0, airport_size::large);
  std::map<std::string, int> counts;
  std::mt19937               rng(3);
  for (int draw = 0; draw < 4000; ++draw)
    if (const auto pick = pick_place_cai(candidates, query, rng); pick.chosen)
      ++counts[pick.chosen->id];
  CHECK(counts["small"] == doctest::Approx(2800).epsilon(0.08));
  CHECK(counts["medium"] == doctest::Approx(1000).epsilon(0.15));
  CHECK(counts["large"] == doctest::Approx(200).epsilon(0.4));
  // jets: never small while medium / large are there; only small: still found
  query.sizes = airport_size_weights_cai(mx::db::plane_category::jets);
  counts.clear();
  for (int draw = 0; draw < 300; ++draw)
    if (const auto pick = pick_place_cai(candidates, query, rng); pick.chosen)
      ++counts[pick.chosen->id];
  CHECK(counts["small"] == 0);
  const auto only_small = pick_place_cai({ candidates[0] }, query, rng);
  REQUIRE(only_small.chosen.has_value());
  CHECK(only_small.size == "small");

  // the landings
  const auto ga = ga_landings_range_cai(mx::db::plane_category::props);
  CHECK(ga.highest == 4);
  const auto jets = ga_landings_range_cai(mx::db::plane_category::airliner);
  CHECK(jets.highest == 2);
  std::map<int, int> landings;
  for (std::uint32_t seed = 1; seed <= 2000; ++seed)
    ++landings[draw_landings_cai(ga, seed)];
  CHECK(landings[1] + landings[2] > 1500);
  CHECK(landings[4] < 200);
  CHECK(landings[4] > 0);
  landings.clear();
  for (std::uint32_t seed = 1; seed <= 1000; ++seed)
    ++landings[draw_landings_cai(jets, seed)];
  CHECK(landings[1] == doctest::Approx(800).epsilon(0.1));
  CHECK(landings.count(3) == 0);
  CHECK(ga_highest_leg_nm_cai(mx::db::plane_category::jets) == doctest::Approx(k_ga_jets_max_max_leg_nm));
  CHECK(ga_leg_range_cai(leg_step{}, 100.0, 900.0, k_ga_jets_max_max_leg_nm).max_nm == doctest::Approx(900.0));
  CHECK(ga_leg_range_cai(leg_step{}, 100.0, 900.0).max_nm == doctest::Approx(k_ga_max_max_leg_nm));
}

// build 95: Medevac "unknown exact location": the search marker, the leg, the hint; the sketch
TEST_CASE("generate: unknown exact location and the search sketch (build 95)")
{
  // the search marker: 0.4-0.6 nm away; a wet point is passed over
  std::mt19937 rng(11);
  int          probes = 0;
  terrain_fn   terrain = [&probes](double, double) -> std::optional<mx::sim::terrain_sample> {
    ++probes;
    mx::sim::terrain_sample sample;
    sample.elev_m = 100.0;
    sample.is_wet = probes <= 5;   // the first point (5 probes) is water
    return sample;
  };
  std::string note;
  const auto  at = search_marker_at_cai(32.0, 34.8, rng, terrain, note);
  const double away_nm = mx::engine::distance_m_cai({ 32.0, 34.8 }, { at.first, at.second }) / mx::engine::k_m_per_nm;
  CHECK(away_nm >= k_search_marker_min_nm - 0.001);
  CHECK(away_nm <= k_search_marker_max_nm + 0.001);
  CHECK(note.find("try 2") != std::string::npos);
  const auto plain = search_marker_at_cai(32.0, 34.8, rng, {}, note);
  CHECK(note.find("no terrain check") != std::string::npos);
  (void)plain;

  // the leg: the search marker, no marker at the scene, the unknown start and a vague hint
  place spot;
  spot.kind      = place_kind::osm_spot;
  spot.name      = "Wadi Trail";
  spot.detail    = "path (dirt)";
  spot.lat       = 32.0;
  spot.lon       = 34.8;
  spot.search_at = at;
  CHECK(search_hint_kind_cai(spot) == "trail");
  leg_build_input input;
  input.role       = leg_role::pickup;
  input.target     = spot;
  input.helicopter = true;
  input.seed       = 4;
  const auto built = build_leg_cai(input);
  REQUIRE(built.leg.unknown.has_value());
  CHECK(built.leg.unknown->lat == doctest::Approx(at.first));
  CHECK(std::any_of(built.objects.begin(), built.objects.end(), [](const auto& object) { return object.id == k_search_marker_object; }));
  CHECK(std::any_of(built.leg.markers.begin(), built.leg.markers.end(), [](const auto& marker) {
    const auto* single = std::get_if<mx::mission::marker_single>(&marker.kind);
    return single != nullptr && single->object == k_search_marker_object;
  }));
  REQUIRE(built.messages.size() == 3);
  const std::string start_text = built.messages[0].text.lines.empty() ? std::string{} : built.messages[0].text.lines.front();
  const std::string near_text  = built.messages[1].text.lines.empty() ? std::string{} : built.messages[1].text.lines.front();
  CHECK(start_text.find("not known") != std::string::npos);
  CHECK(near_text.find("trail") != std::string::npos);
  CHECK(near_text.find("people") == std::string::npos);
  spot.detail = "residential (asphalt)";
  CHECK(search_hint_kind_cai(spot) == "road");
  spot.kind = place_kind::helipad;
  CHECK(search_hint_kind_cai(spot) == "place");

  // the file keeps it (and the schema knows it)
  mx::mission::mission made;
  made.info.id    = "generated_medevac";
  made.info.title = "Search";
  made.flight_plan.legs.push_back(built.leg);
  for (const auto& object : built.objects)
    made.objects.push_back(object);
  const auto                          doc = mx::mission::io::write_mission_cai(made);
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(std::filesystem::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  mx::mission::io::load_report report;
  CHECK(checker.validate_cai(doc, report));
  for (const auto& found : report.results)
    if (found.level == mx::mission::io::severity::error)
      FAIL_CHECK(found.path << ": " << found.text);
  mx::mission::mission back;
  mx::mission::io::load_report back_report;
  CHECK(mx::mission::io::read_mission_cai(doc, back, back_report));
  REQUIRE(back.flight_plan.legs.size() == 1);
  REQUIRE(back.flight_plan.legs[0].unknown.has_value());
  CHECK(back.flight_plan.legs[0].unknown->lon == doctest::Approx(at.second));

  // the sketch: 5-10 nm across, never centred on the spot, a new one per seed
  int boxes = 0;
  for (std::uint32_t seed = 1; seed <= 40; ++seed)
  {
    const auto sketch = mx::map::make_search_sketch_cai({ 32.0, 34.8 }, seed);
    CHECK(sketch.radius_m >= mx::map::k_sketch_min_radius_nm * mx::engine::k_m_per_nm - 1.0);
    CHECK(sketch.radius_m <= mx::map::k_sketch_max_radius_nm * mx::engine::k_m_per_nm + 1.0);
    const double off_m = mx::engine::distance_m_cai(sketch.centre, { 32.0, 34.8 });
    CHECK(off_m > sketch.radius_m * 0.1);
    CHECK(off_m <= sketch.radius_m * mx::map::k_sketch_max_offset_part + 1.0);
    CHECK(sketch.stroke.size() > 20);
    CHECK(sketch.stroke2.size() > 20);
    boxes += sketch.box ? 1 : 0;
  }
  CHECK(boxes > 0);
  CHECK(boxes < 40);
  const auto first  = mx::map::make_search_sketch_cai({ 32.0, 34.8 }, 1);
  const auto second = mx::map::make_search_sketch_cai({ 32.0, 34.8 }, 2);
  CHECK(first.centre.lat != doctest::Approx(second.centre.lat));
}

// build 96: a plane's landing target is never on the runway; a ramp start keeps its heading
TEST_CASE("generate: the landing target off the runway (build 96)")
{
  airport_features features;
  runway_strip     runway;
  runway.end1    = { 46.000, -121.530 };
  runway.end2    = { 46.000, -121.520 };   // east-west, about 770 m
  runway.width_m = 20.0;
  runway.name    = "09/27";
  features.runways.push_back(runway);
  std::string why;
  const auto  beside = off_runway_target_cai({ 46.0, -121.525 }, features, why);
  REQUIRE(beside.has_value());
  const double off_m = mx::engine::distance_m_cai({ 46.0, -121.525 }, *beside);
  CHECK(off_m == doctest::Approx(10.0 + k_target_beside_runway_m).epsilon(0.05));
  CHECK(why.find("09/27") != std::string::npos);
  // a second runway to the north: the target goes south
  runway_strip other = runway;
  other.end1         = { 46.010, -121.530 };
  other.end2         = { 46.010, -121.520 };
  other.name         = "10/28";
  features.runways.push_back(other);
  const auto south = off_runway_target_cai({ 46.0, -121.525 }, features, why);
  REQUIRE(south.has_value());
  CHECK(south->lat < 46.0);
  CHECK_FALSE(off_runway_target_cai({ 46.0, -121.525 }, airport_features{}, why).has_value());

  // the leg: no ramp -> beside the runway; with a ramp -> over the ramp
  place airport;
  airport.kind = place_kind::airport;
  airport.name = "Trout Lake";
  airport.icao = "66WA";
  airport.lat  = 46.0;
  airport.lon  = -121.525;
  leg_build_input input;
  input.role       = leg_role::landing;
  input.target     = airport;
  input.helicopter = false;
  input.features   = &features;
  auto lmbda_centre = [](const built_leg& built) {
    const auto& area = std::get<mx::mission::task_location>(built.leg.tasks.front().kind).where;
    return std::get<mx::mission::area_circle>(area.shape).center->at.value();
  };
  auto built = build_leg_cai(input);
  CHECK(mx::engine::distance_m_cai({ 46.0, -121.525 }, { lmbda_centre(built).lat, lmbda_centre(built).lon }) > 40.0);
  mx::db::ramp_row ramp;
  ramp.airport_id = 7;
  ramp.name       = "New Ramp Start 156";
  ramp.lat        = 46.002;
  ramp.lon        = -121.524;
  ramp.for_planes = "|props|";
  features.ramp_rows.push_back(ramp);
  mx::map::ramp_wish wish;
  wish.category    = mx::db::plane_category::props;
  input.park_wish  = wish;
  built            = build_leg_cai(input);
  REQUIRE(built.leg.target.park.has_value());
  CHECK(lmbda_centre(built).lat == doctest::Approx(46.002));

  // a ramp start keeps its heading in the mission (any start moves the plane there)
  place start;
  start.name        = "KPDX";
  start.lat         = 45.59;
  start.lon         = -122.59;
  start.heading_deg = 270.0;
  const auto made = new_generated_mission_cai(recipe_for_cai(mission_type::ga_explore), start, "");
  REQUIRE(made.start.heading_deg.has_value());
  start.heading_deg.reset();
  CHECK_FALSE(new_generated_mission_cai(recipe_for_cai(mission_type::ga_explore), start, "").start.heading_deg.has_value());
}


// ======================================================================================
// 101 fix1: where a helicopter lands, and how precisely; a plane's airport area
// ======================================================================================
TEST_CASE("generate: a helicopter's landing: precise on a known pad, else a ring (101 fix1)")
{
  CHECK(clamp_land_radius_cai(5.0) == doctest::Approx(k_land_radius_min_m));
  CHECK(clamp_land_radius_cai(1500.0) == doctest::Approx(k_land_radius_max_m));
  CHECK(clamp_land_radius_cai(150.0) == doctest::Approx(150.0));

  // a road pick-up: 300 m with the rings (102 fix7)
  place spot = make_place_cai(place_kind::osm_spot, "osm:way/1", 32.0, 35.0);
  auto  plan = helicopter_land_plan_cai(spot, leg_role::pickup, nullptr, std::nullopt, 1);
  CHECK(plan.radius_m == doctest::Approx(k_scene_land_radius_m));
  CHECK(plan.rings);

  // 102 fix5: a hospital: X-Plane's helipad first (20 m, no ring), else OSM's (50 m, the ring, a
  // warning), else 100 m and a warning
  place hospital  = make_place_cai(place_kind::hospital, "osm:node/2", 32.0, 35.0);
  hospital.name   = "Bay Hospital";
  hospital.pad_at = std::make_pair(32.0005, 35.0);
  airport_features features;
  features.helipads.push_back({ { 32.001, 35.0 }, 20.0, "H1" });   // about 110 m away
  plan = helicopter_land_plan_cai(hospital, leg_role::hospital, &features, std::nullopt, 1);   // X-Plane's wins over OSM's
  CHECK(plan.radius_m == doctest::Approx(k_precise_land_radius_m));
  CHECK_FALSE(plan.rings);
  CHECK(plan.on_pad);
  CHECK(plan.at.lat == doctest::Approx(32.001));
  CHECK(plan.warning.empty());
  plan = helicopter_land_plan_cai(hospital, leg_role::hospital, nullptr, std::nullopt, 1);   // OSM's only
  CHECK(plan.radius_m == doctest::Approx(k_osm_pad_land_radius_m));
  CHECK(plan.rings);
  CHECK(plan.on_pad);
  CHECK(plan.at.lat == doctest::Approx(32.0005));
  CHECK(plan.warning.find("OpenStreetMap") != std::string::npos);
  hospital.pad_at.reset();
  features.helipads.front().at = { 32.01, 35.0 };   // 1.1 km: not the hospital's
  plan = helicopter_land_plan_cai(hospital, leg_role::hospital, &features, std::nullopt, 1);
  CHECK(plan.radius_m == doctest::Approx(k_hospital_no_pad_radius_m));
  CHECK(plan.rings);
  CHECK(plan.warning.find("Bay Hospital") != std::string::npos);

  // an airport: the picked ramp / helipad; none: a runway point; nothing known: the area (500 m)
  place airport = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  mx::mission::park_spot ramp;
  ramp.lat  = 32.002;
  ramp.lon  = 35.001;
  ramp.name = "A1";
  plan = helicopter_land_plan_cai(airport, leg_role::landing, nullptr, ramp, 1);
  CHECK(plan.radius_m == doctest::Approx(k_precise_land_radius_m));
  CHECK_FALSE(plan.rings);
  CHECK(plan.at.lat == doctest::Approx(32.002));
  airport_features runways;
  runways.runways.push_back({ { 32.0, 34.99 }, { 32.0, 35.01 }, 30.0, "09/27" });   // about 1.9 km
  for (std::uint32_t seed = 1; seed < 7; ++seed)
  {
    plan = helicopter_land_plan_cai(airport, leg_role::landing, &runways, std::nullopt, seed);
    CHECK(plan.radius_m == doctest::Approx(k_precise_land_radius_m));
    CHECK(plan.at.lat == doctest::Approx(32.0).epsilon(1e-4));            // on the centreline
    CHECK(plan.at.lon >= 34.99);
    CHECK(plan.at.lon <= 35.01);
    CHECK(plan.why.find("runway 09/27") != std::string::npos);
  }
  plan = helicopter_land_plan_cai(airport, leg_role::landing, nullptr, std::nullopt, 1);
  CHECK(plan.radius_m == doctest::Approx(k_area_land_radius_m));

  // back to base: the ramp when one was picked, else the start spot itself (precise either way)
  place home = make_place_cai(place_kind::start_point, "start", 32.0, 35.0);
  plan       = helicopter_land_plan_cai(home, leg_role::return_home, &runways, ramp, 1);
  CHECK(plan.at.lat == doctest::Approx(32.002));
  plan = helicopter_land_plan_cai(home, leg_role::return_home, &runways, std::nullopt, 1);
  CHECK(plan.radius_m == doctest::Approx(k_precise_land_radius_m));
  CHECK(plan.at.lat == doctest::Approx(32.0));
  CHECK(plan.at.lon == doctest::Approx(35.0));
}

TEST_CASE("generate: a plane's airport area: the boundary, else the runways' outline (101 fix1)")
{
  airport_features features;
  mx::db::runway_row runway;
  runway.lat1    = 32.0;
  runway.lon1    = 34.99;
  runway.lat2    = 32.0;
  runway.lon2    = 35.01;
  runway.width_m = 30.0;
  features.airport_runways = { runway };
  std::string why;
  // no boundary: the runway's outline grown by k_plane_area_grace_m (a ramp 120 m beside it is in)
  auto area = plane_airport_area_cai(features, why);
  REQUIRE(area.size() >= 4);
  CHECK(why.find("outline") != std::string::npos);
  CHECK(mx::engine::inside_polygon_cai({ 32.0011, 35.0 }, area));
  CHECK_FALSE(mx::engine::inside_polygon_cai({ 32.003, 35.0 }, area));   // 330 m away: out
  // a boundary that holds the runway: used as it is
  features.boundary = "31.99,34.98|31.99,35.02|32.01,35.02|32.01,34.98";
  area              = plane_airport_area_cai(features, why);
  CHECK(area.size() == 4);
  CHECK(why.find("boundary") != std::string::npos);
  // a boundary round the terminal only (the runway's middle is outside): the outline instead
  features.boundary = "32.005,35.005|32.005,35.008|32.008,35.008|32.008,35.005";
  area              = plane_airport_area_cai(features, why);
  CHECK(why.find("outline") != std::string::npos);
  // a plane's leg at the airport uses the area (a polygon), not the 1500 m circle
  features.boundary.clear();
  place           airport = make_place_cai(place_kind::airport, "icao:AAA1", 32.0, 35.0);
  leg_build_input input;
  input.role       = leg_role::landing;
  input.target     = airport;
  input.helicopter = false;
  input.features   = &features;
  const auto built = build_leg_cai(input);
  const auto& on_ground = std::get<mx::mission::task_location>(built.leg.tasks[0].kind);
  CHECK(std::holds_alternative<mx::mission::area_polygon>(on_ground.where.shape));
}


// 102 fix5: a hospital without a helipad is skipped, at most k_hospital_pad_tries hospitals
TEST_CASE("generate: a hospital without a helipad: another one, then it is used anyway (102 fix5)")
{
  auto hospitals = std::make_shared<fixed_place_source_cai>(
    "hospitals", std::vector<place>{ make_place_cai(place_kind::hospital, "no_pad_1", 32.1, 35.0), make_place_cai(place_kind::hospital, "no_pad_2", 32.1, 35.01),
                                     make_place_cai(place_kind::hospital, "with_pad", 32.1, 35.02) });
  const place_sources sources = { hospitals };
  build_state         state;
  state.lat       = 32.0;
  state.lon       = 35.0;
  state.leg_index = 1;
  state.leg_count = 3;
  const leg_step hospital = medevac_recipe_cai().step_for_leg_cai(1, 3);
  int            asked    = 0;
  // only "with_pad" has a helipad
  auto lmbda_pad = [&](const place& found) {
    ++asked;
    return found.id == "with_pad";
  };
  // at most 2 hospitals are looked at: the second is kept when it has no pad either
  for (std::uint32_t seed = 1; seed < 20; ++seed)
  {
    std::mt19937 rng(seed);
    asked                     = 0;
    const target_result found = find_leg_target_cai(hospital, state, sources, rng, {}, {}, {}, lmbda_pad);
    REQUIRE(found.target.has_value());
    CHECK(asked <= k_hospital_pad_tries);
    if (found.target->id != "with_pad")
      CHECK(asked == k_hospital_pad_tries);   // two without a pad: the last one is used
  }
}


// 102 fix7: who hovers, where the hover spot is, the scene's limits, a pool's missing object
TEST_CASE("generate: Medevac land / hover rules, the hover spot, the scene limits (102 fix7)")
{
  const auto& data = medevac_data_cai();
  const auto  lmbda_scenario = [&data](const char* id) {
    const auto found = std::find_if(data.scenarios.begin(), data.scenarios.end(), [id](const scenario& item) { return item.id == id; });
    REQUIRE(found != data.scenarios.end());
    return &*found;
  };
  place road = make_place_cai(place_kind::osm_spot, "osm:way/1", 32.0, 35.0);
  road.detail = "primary";
  place trail = make_place_cai(place_kind::osm_spot, "osm:way/2", 32.0, 35.0);
  trail.detail = "path";
  // our rules: a road lands, a trail may hover; the hint wins; hospitals never hover
  CHECK_FALSE(pickup_hovers_cai(road, nullptr));
  CHECK(pickup_hovers_cai(trail, nullptr));
  CHECK_FALSE(pickup_hovers_cai(road, lmbda_scenario("main_road")));
  CHECK(pickup_hovers_cai(trail, lmbda_scenario("mountain_rescue")));
  CHECK(lmbda_scenario("ski_rescue")->pickup.way == "piste");
  CHECK(pickup_hovers_cai(trail, lmbda_scenario("ski_rescue")));
  scenario hinted = *lmbda_scenario("main_road");
  hinted.pickup.task = k_pickup_task_land_hover;
  CHECK(pickup_hovers_cai(road, &hinted));
  hinted = *lmbda_scenario("mountain_rescue");
  hinted.pickup.task = k_pickup_task_land;
  CHECK_FALSE(pickup_hovers_cai(trail, &hinted));
  CHECK_FALSE(pickup_hovers_cai(make_place_cai(place_kind::hospital, "osm:node/3", 32.0, 35.0), lmbda_scenario("mountain_rescue")));
  // an unknown hint: our rules
  std::string error;
  const auto  parsed = parse_scenario_data_cai(R"({"format":1,"scenarios":[{"id":"x","weight":1,"story":"s","pickup":{"way":"trail","task":"swim"}}]})", error);
  REQUIRE_MESSAGE(parsed.has_value(), error);
  CHECK(parsed->scenarios[0].pickup.task.empty());

  // the hover spot: away from the objects (all north of the spot: the spot is south)
  const mx::engine::geo_point spot{ 32.0, 35.0 };
  std::vector<placed_object>  north_side;
  for (const double bearing : { 350.0, 0.0, 10.0 })
  {
    const auto at = mx::engine::destination_cai(spot, bearing, 25.0);
    north_side.push_back({ "p", "mx_library/people/men/man_stand.obj", at.lat, at.lon, 0.0, std::nullopt });
  }
  const auto hover = hover_spot_cai(spot, north_side, 90.0);
  CHECK(mx::engine::distance_m_cai(spot, hover) == doctest::Approx(k_hover_offset_m).epsilon(0.01));
  CHECK(mx::engine::bearing_deg_cai(spot, hover) == doctest::Approx(180.0).epsilon(0.01));
  // no objects: beside the way
  CHECK(mx::engine::bearing_deg_cai(spot, hover_spot_cai(spot, {}, 90.0)) == doctest::Approx(180.0).epsilon(0.01));
  CHECK(mx::engine::bearing_deg_cai(spot, hover_spot_cai(spot, {}, 0.0)) == doctest::Approx(90.0).epsilon(0.01));

  // a trail pick-up: land 300 m around the hover spot, hover 20 m; the hover spot 35 m from the scene
  leg_build_input input;
  input.role          = leg_role::pickup;
  input.target        = trail;
  input.scenario_used = lmbda_scenario("mountain_rescue");
  input.data          = &data;
  input.seed          = 7;
  const built_leg built = build_leg_cai(input);
  const auto&     task  = std::get<mx::mission::task_land_hover>(built.leg.tasks[0].kind);
  REQUIRE(task.hover.has_value());
  CHECK(mx::mission::hover_allowed_cai(task));
  REQUIRE(built.leg.target.no_help_within_nm.has_value());   // 102 fix12: a scene: no help in the last 5 nm
  CHECK(*built.leg.target.no_help_within_nm == doctest::Approx(k_scene_no_help_nm));
  CHECK(task.hover->radius_m == doctest::Approx(k_hover_radius_m));
  CHECK(task.land->radius_m == doctest::Approx(k_scene_land_radius_m));
  // a pad: no hover (a landing challenge)
  place hospital = make_place_cai(place_kind::hospital, "osm:node/4", 32.0, 35.0);
  hospital.pad_at = std::make_pair(32.0002, 35.0);
  input               = leg_build_input{};
  input.role          = leg_role::hospital;
  input.target        = hospital;
  input.data          = &data;
  const built_leg to_hospital = build_leg_cai(input);
  CHECK_FALSE(mx::mission::hover_allowed_cai(std::get<mx::mission::task_land_hover>(to_hospital.leg.tasks[0].kind)));
  CHECK_FALSE(to_hospital.leg.target.no_help_within_nm.has_value());   // 102 fix12: a hospital: help to the end

  // the limits: kinds by file; far objects brought back (road: 100 m, a fire truck 50 m; wilderness 50 / 80 m)
  CHECK(scene_object_kind_cai("mx_library/vehicles/civil_service/firetruck.obj") == "fire");
  CHECK(scene_object_kind_cai("mx_library/crashed/vehicles/suv_left_hit.obj") == "vehicle");
  CHECK(scene_object_kind_cai("RescueX/cars/RTW_ASB_1.obj") == "vehicle");
  CHECK(scene_object_kind_cai("mx_library/people/men/man_stand.obj") == "people");
  const auto lmbda_at = [&spot](const char* file, double away_m) {
    const auto at = mx::engine::destination_cai(spot, 45.0, away_m);
    return placed_object{ "o", file, at.lat, at.lon, 0.0, std::nullopt };
  };
  std::vector<placed_object> road_scene = { lmbda_at("mx_library/people/men/man_stand.obj", 150.0),
                                            lmbda_at("mx_library/vehicles/civil_service/firetruck.obj", 70.0),
                                            lmbda_at("mx_library/vehicles/cars/suv.obj", 60.0) };
  CHECK_FALSE(cap_scene_cai(road_scene, spot, false, nullptr).empty());
  REQUIRE(road_scene.size() == 3);
  CHECK(mx::engine::distance_m_cai(spot, { road_scene[0].lat, road_scene[0].lon }) == doctest::Approx(k_road_people_max_m).epsilon(0.01));
  CHECK(mx::engine::distance_m_cai(spot, { road_scene[1].lat, road_scene[1].lon }) == doctest::Approx(k_fire_truck_max_m).epsilon(0.01));
  CHECK(mx::engine::distance_m_cai(spot, { road_scene[2].lat, road_scene[2].lon }) == doctest::Approx(60.0).epsilon(0.01));   // inside its limit
  std::vector<placed_object> wild_scene = { lmbda_at("mx_library/people/men/man_stand.obj", 70.0), lmbda_at("mx_library/vehicles/cars/suv.obj", 90.0) };
  cap_scene_cai(wild_scene, spot, true, nullptr);
  CHECK(mx::engine::distance_m_cai(spot, { wild_scene[0].lat, wild_scene[0].lon }) == doctest::Approx(k_wild_people_max_m).epsilon(0.01));
  CHECK(mx::engine::distance_m_cai(spot, { wild_scene[1].lat, wild_scene[1].lon }) == doctest::Approx(k_wild_vehicle_max_m).epsilon(0.01));
  std::vector<placed_object> near_scene = { lmbda_at("mx_library/people/men/man_stand.obj", 20.0) };
  CHECK(cap_scene_cai(near_scene, spot, true, nullptr).empty());   // nothing to change

  // a pool's object that X-Plane lacks: the next one; none: left out
  const std::vector<std::string> pool = { "RescueX/a.obj", "RescueX/b.obj", "mx_library/c.obj" };
  std::mt19937 rng(3);
  const auto   lmbda_mx_only = [](const std::string& file) { return file.rfind("mx_library/", 0) == 0; };
  for (int round = 0; round < 10; ++round)
    CHECK(pick_pool_object_cai(pool, rng, lmbda_mx_only) == "mx_library/c.obj");
  CHECK(pick_pool_object_cai(pool, rng, [](const std::string&) { return false; }).empty());
  CHECK_FALSE(pick_pool_object_cai(pool, rng, {}).empty());   // no check: any
  // the hospital's ambulance pool: mx_library first in the file, RescueX as more choices
  CHECK(data.pools.at("ambulance_select").front().rfind("mx_library/", 0) == 0);
}

// 102 fix10: the last Generate's choices are kept (the settings) and read back
TEST_CASE("generate: the choices to JSON and back (102 fix10)")
{
  generate_choices chosen;
  chosen.type                 = mission_type::medevac;
  chosen.legs                 = legs_plan::full;
  chosen.reveal_one_at_a_time = true;
  chosen.unknown_location     = true;
  chosen.call_min_nm          = 7.0;
  chosen.call_max_nm          = 22.0;
  chosen.scenario_id          = "mountain_rescue";
  const auto back = choices_from_json_cai(nlohmann::json::parse(choices_to_json_cai(chosen).dump()));
  CHECK(back.type == mission_type::medevac);
  CHECK(back.legs == legs_plan::full);
  CHECK(back.reveal_one_at_a_time);
  CHECK(back.unknown_location);
  CHECK(back.call_min_nm == doctest::Approx(7.0));
  CHECK(back.call_max_nm == doctest::Approx(22.0));
  CHECK(back.scenario_id == "mountain_rescue");
  CHECK_FALSE(back.start_time.has_value());   // 110: none set, none back
  // 110: the resolved Advanced settings go through the plan file
  chosen.start_time              = mx::mission::mission_info::start_time_info{};
  chosen.start_time->day_of_year = 200;
  chosen.start_time->hour        = 18;
  chosen.start_time->minute      = 5;
  chosen.fuel_kg         = 90.0;
  const auto with_values = choices_from_json_cai(nlohmann::json::parse(choices_to_json_cai(chosen).dump()));
  REQUIRE(with_values.start_time.has_value());
  CHECK(with_values.start_time->hour == 18);
  CHECK(with_values.start_time->minute == 5);
  CHECK_FALSE(with_values.payload_kg.has_value());
  CHECK(with_values.fuel_kg.value_or(0.0) == doctest::Approx(90.0));
  // not an object, or missing values: the defaults
  const auto empty = choices_from_json_cai(nlohmann::json::array());
  CHECK_FALSE(empty.reveal_one_at_a_time);
  CHECK(empty.legs == legs_plan::full);
}
