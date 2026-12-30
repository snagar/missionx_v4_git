// =====================================================================================
// tests/test_flight_plan.cpp
// Developer: Snagar.Dev
//
// Build 103: the flight plan core: the route parser (with invented places, never real nav
// data), the JSON form, saving, the plans list, and the X-Plane FMS export.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <thread>

#include "core/flightplan/flight_plan.hpp"
#include "core/flightplan/fms_export.hpp"
#include "core/flightplan/route_parser.hpp"
#include "core/flightplan/runway_wind.hpp"
#include "core/nav/nav_index.hpp"

using namespace mx::flightplan;

namespace
{

// invented places: two airports, a SID / STAR each, fixes; "TWIN" exists twice (north and south)
const place_candidate k_from{ "XAAA", point_kind::airport, 45.0, -120.0, "", "Alpha Field" };
const place_candidate k_to{ "XBBB", point_kind::airport, 43.0, -120.0, "", "Bravo Field" };

place_finder test_finder_cai()
{
  place_finder finder;
  finder.places = [](const std::string& ident) {
    std::vector<place_candidate> out;
    if (ident == "FIXAA")
      out.push_back({ "FIXAA", point_kind::fix, 44.8, -120.1, "XX", "" });
    if (ident == "FIXBB")
      out.push_back({ "FIXBB", point_kind::fix, 44.0, -120.2, "XX", "" });
    if (ident == "VORC")
      out.push_back({ "VORC", point_kind::vor, 43.5, -120.0, "XX", "Charlie" });
    if (ident == "TWIN")
    {
      out.push_back({ "TWIN", point_kind::ndb, 10.0, -120.0, "YY", "far" });
      out.push_back({ "TWIN", point_kind::ndb, 44.5, -120.0, "XX", "near" });
    }
    if (ident == "FIXZZ")
      out.push_back({ "FIXZZ", point_kind::fix, 43.2, -120.1, "XX", "" });
    if (ident == "XCCC")
      out.push_back({ "XCCC", point_kind::airport, 44.2, -119.5, "", "Charlie Field" });
    return out;
  };
  finder.procedure = [](const std::string& airport, const std::string& name, bool departure) -> std::optional<procedure_info> {
    if (departure && airport == "XAAA" && name == "ALPHA1")
      return procedure_info{ "ALPHA1", { "FIXAA" } };
    if (!departure && airport == "XBBB" && name == "BRAVO2")
      return procedure_info{ "BRAVO2", { "FIXZZ" } };
    return std::nullopt;
  };
  return finder;
}

std::filesystem::path fresh_cai(const char* name)
{
  const auto folder = std::filesystem::temp_directory_path() / name;
  std::error_code error;
  std::filesystem::remove_all(folder, error);
  std::filesystem::create_directories(folder);
  return folder;
}

} // namespace

TEST_CASE("flight plan: map point words (103)")
{
  CHECK(coordinate_word_cai(45.5321, -122.6134) == "45.532N/122.613W");
  CHECK(coordinate_word_cai(-33.9, 151.2) == "33.900S/151.200E");
  auto at = read_coordinate_cai("45.532N/122.613W");
  REQUIRE(at.has_value());
  CHECK(at->first == doctest::Approx(45.532));
  CHECK(at->second == doctest::Approx(-122.613));
  at = read_coordinate_cai("4530N12236W");
  REQUIRE(at.has_value());
  CHECK(at->first == doctest::Approx(45.5));
  CHECK(at->second == doctest::Approx(-122.6));
  at = read_coordinate_cai("45n122w");
  REQUIRE(at.has_value());
  CHECK(at->second == doctest::Approx(-122.0));
  CHECK_FALSE(read_coordinate_cai("95N122W").has_value());
  CHECK_FALSE(read_coordinate_cai("KPDX").has_value());
  CHECK(is_airway_word_cai("Q1"));
  CHECK(is_airway_word_cai("UL9"));
  CHECK(is_airway_word_cai("J501"));
  CHECK(is_airway_word_cai("v25"));
  CHECK_FALSE(is_airway_word_cai("EASON"));
  CHECK_FALSE(is_airway_word_cai("N0470F370"));
  CHECK(cruise_from_level_cai("N0470F370") == 37000);
  CHECK(cruise_from_level_cai("A045") == 4500);
  CHECK_FALSE(cruise_from_level_cai("FL370").has_value());
}

TEST_CASE("flight plan: the route parser (103)")
{
  const auto finder = test_finder_cai();

  SUBCASE("SID, airway, direct, STAR, speed / level")
  {
    const auto route = parse_route_cai("XAAA alpha1 FIXAA N0120A090 Q1 FIXBB DCT VORC FIXZZ BRAVO2 XBBB", k_from, k_to, finder);
    CHECK(route.sid == "ALPHA1");
    CHECK(route.sid_transition == "FIXAA");
    CHECK(route.star == "BRAVO2");
    CHECK(route.star_transition == "FIXZZ");
    CHECK(route.cruise_ft == 9000);
    REQUIRE(route.points.size() == 6);   // From, FIXAA, FIXBB, VORC, FIXZZ, To
    CHECK(route.points[0].via == k_via_departure);
    CHECK(route.points[1].ident == "FIXAA");
    CHECK(route.points[1].via == "ALPHA1");
    CHECK(route.points[1].in_procedure);
    CHECK(route.points[2].ident == "FIXBB");
    CHECK(route.points[2].via == "Q1");   // not followed yet: a note, no problem
    CHECK(route.points[3].via == k_via_direct);
    CHECK(route.points[4].in_procedure);
    CHECK(route.points[5].via == k_via_arrival);
    CHECK_FALSE(route.has_problems_cai());
    REQUIRE(route.notes.size() == 1);
    CHECK(route.notes[0].word == 4);
    CHECK_FALSE(route.notes[0].problem);
    CHECK(route.enroute_count_cai() == 2);
    CHECK(route.length_nm_cai() > 100.0);
  }
  SUBCASE("the nearest of two places with the same name wins")
  {
    const auto route = parse_route_cai("TWIN", k_from, k_to, finder);
    REQUIRE(route.points.size() == 3);
    CHECK(route.points[1].lat == doctest::Approx(44.5));
  }
  SUBCASE("map points, an airport on the way, unknown words")
  {
    const auto route = parse_route_cai("44.900N/120.500W  XCCC nothing 4430N12000W", k_from, k_to, finder);
    REQUIRE(route.points.size() == 5);
    CHECK(route.points[1].kind == point_kind::map_point);
    CHECK(route.points[1].ident == "44.900N/120.500W");
    CHECK(route.points[2].kind == point_kind::airport);
    CHECK(route.points[3].ident == "44.500N/120.000W");
    CHECK(route.has_problems_cai());
    REQUIRE(route.notes.size() == 1);
    CHECK(route.notes[0].word == 2);
    CHECK(route.words[2].start == 23);
    CHECK(route.words[2].length == 7);
  }
  SUBCASE("no From / To yet, an empty route")
  {
    const auto route = parse_route_cai("FIXAA FIXBB", std::nullopt, std::nullopt, finder);
    CHECK(route.points.size() == 2);
    CHECK(parse_route_cai("", k_from, k_to, finder).points.size() == 2);   // Direct
  }
}

TEST_CASE("flight plan: places by ident in the nav index (103)")
{
  mx::nav::nav_index_cai index;
  index.load_text_cai("I\n1100 Version\n\n 44.000000 -120.000000 FIXQQ ENRT XX 2115159\n 10.000000  -60.000000 FIXQQ ENRT YY 2115159\n99\n",
                      "I\n1150 Version\n\n3  44.100000 -120.200000 100 11450 130 15.0 VQQ ENRT XX VICTOR QQ VOR/DME\n"
                      "12 44.100000 -120.200000 100 11450 130 0.0 VQQ ENRT XX VICTOR QQ VOR/DME\n99\n",
                      "");
  const auto fixes = index.places_by_ident_cai("FIXQQ", 44.5, -120.0);
  REQUIRE(fixes.size() == 2);
  CHECK(fixes[0].lat == doctest::Approx(44.0));   // nearest first
  const auto vor = index.places_by_ident_cai("VQQ", 44.5, -120.0);
  REQUIRE(vor.size() == 1);   // the VOR, not its DME too
  CHECK(vor[0].kind == mx::nav::fix_kind::vor);
}

TEST_CASE("flight plan: JSON, saving, the list and deleting (103)")
{
  flight_plan plan;
  plan.from          = { "XAAA", "10L" };
  plan.to            = { "XBBB", "28R" };
  plan.alternate     = { "XCCC", "" };
  plan.kind          = k_kind_ifr;
  plan.route         = "ALPHA1 FIXAA Q1 FIXBB BRAVO2";
  plan.cruise_ft     = 37000;
  plan.takeoff.notes = "flaps 5";
  plan.airac         = "2406";

  std::string error;
  auto        back = plan_from_json_cai(plan_to_json_cai(plan), error);
  REQUIRE(back.has_value());
  back->made_with = plan.made_with;
  CHECK(*back == plan);
  CHECK_FALSE(plan_from_json_cai(nlohmann::json{ { "format", 99 } }, error).has_value());

  CHECK(plan_file_name_ok_cai("KPDX-KSFO"));
  CHECK(plan_file_name_ok_cai("Morning run 2"));
  CHECK_FALSE(plan_file_name_ok_cai("current"));
  CHECK_FALSE(plan_file_name_ok_cai("a/b"));
  CHECK_FALSE(plan_file_name_ok_cai(".hidden"));
  CHECK_FALSE(plan_file_name_ok_cai(""));

  const auto folder = fresh_cai("mx_test_flight_plans");
  REQUIRE(save_plan_cai(plan_file_cai(folder, "first"), plan, error));
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));   // file times have one-second steps on some systems
  plan.to.icao = "XCCC";
  REQUIRE(save_plan_cai(plan_file_cai(folder, "second"), plan, error));
  REQUIRE(save_plan_cai(plan_file_cai(folder, k_current_plan_name), plan, error));
  std::ofstream(folder / "broken.json") << "{ not json";

  const auto plans = list_plans_cai(folder);
  REQUIRE(plans.size() == 3);   // not current.json
  CHECK(std::find_if(plans.begin(), plans.end(), [](const plan_summary& p) { return p.name == "second"; }) <
        std::find_if(plans.begin(), plans.end(), [](const plan_summary& p) { return p.name == "first"; }));   // newest first
  const auto broken = std::find_if(plans.begin(), plans.end(), [](const plan_summary& p) { return p.name == "broken"; });
  REQUIRE(broken != plans.end());
  CHECK_FALSE(broken->readable);

  REQUIRE(load_plan_cai(plan_file_cai(folder, "second"), error).has_value());
  CHECK(delete_plan_cai(folder, "first", error));
  CHECK_FALSE(delete_plan_cai(folder, "first", error));
  CHECK_FALSE(delete_plan_cai(folder, k_current_plan_name, error));
  CHECK(list_plans_cai(folder).size() == 2);
  std::error_code fs_error;
  std::filesystem::remove_all(folder, fs_error);
}

TEST_CASE("flight plan: the X-Plane FMS export (103)")
{
  flight_plan plan;
  plan.from      = { "XAAA", "10L" };
  plan.to        = { "XBBB", "28R" };
  plan.cruise_ft = 9000;
  const auto route = parse_route_cai("ALPHA1 FIXAA Q1 FIXBB DCT 44.000N/120.500W VORC FIXZZ BRAVO2", k_from, k_to, test_finder_cai());
  const auto text  = fms_text_cai(plan, route, "2406");
  CHECK(text == "I\n1100 Version\nCYCLE 2406\n"
                "ADEP XAAA\nDEPRWY RW10L\nSID ALPHA1\nSIDTRANS FIXAA\n"
                "ADES XBBB\nDESRWY RW28R\nSTAR BRAVO2\nSTARTRANS FIXZZ\n"
                "NUMENR 5\n"
                "1 XAAA ADEP 0.000000 45.000000 -120.000000\n"
                "11 FIXBB Q1 9000.000000 44.000000 -120.200000\n"
                "28 4400N12030W DRCT 9000.000000 44.000000 -120.500000\n"
                "3 VORC DRCT 9000.000000 43.500000 -120.000000\n"
                "1 XBBB ADES 0.000000 43.000000 -120.000000\n");
  CHECK(fms_file_name_cai(plan, "") == "XAAAXBBB.fms");
  CHECK(fms_file_name_cai(plan, "Morning run") == "Morning run.fms");
  // no runway at To: no STAR either (X-Plane needs DESRWY with a STAR)
  plan.to.runway = "";
  CHECK(fms_text_cai(plan, route, "2406").find("STAR ") == std::string::npos);
}

TEST_CASE("flight plan: the runway the wind favours (103)")
{
  auto wind = metar_wind_cai("XAAA 242153Z 21012KT 5SM -RA BKN045 09/07 A2975");
  REQUIRE(wind.has_value());
  CHECK(wind->dir_deg == 210);
  CHECK(wind->speed_kt == 12);
  CHECK(wind_runway_cai({ "10L", "28R", "10R", "28L", "03", "21" }, *wind) == "21");
  wind = metar_wind_cai("XBBB 242156Z 28015G25KT 10SM");
  REQUIRE(wind.has_value());
  CHECK(wind_runway_cai({ "10", "28", "H1" }, *wind) == "28");
  CHECK(metar_wind_cai("XAAA 242153Z 05005MPS CAVOK")->speed_kt == 10);
  CHECK_FALSE(metar_wind_cai("XAAA 242153Z VRB03KT CAVOK").has_value());
  CHECK_FALSE(wind_runway_cai({ "10", "28" }, *metar_wind_cai("XAAA 00000KT")).has_value());   // calm
  CHECK_FALSE(metar_wind_cai("").has_value());
}
