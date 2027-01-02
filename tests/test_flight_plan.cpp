// =====================================================================================
// tests/test_flight_plan.cpp
// Developer: Snagar.Dev
//
// Build 103: the flight plan core: the route parser (with invented places, never real nav
// data), the JSON form, saving, the plans list, and the X-Plane FMS export.
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>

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
      return procedure_info{ "ALPHA1", { "FIXAA" }, {} };
    if (!departure && airport == "XBBB" && name == "BRAVO2")
      return procedure_info{ "BRAVO2", { "FIXZZ" }, {} };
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

// 108 fix1: a METAR into the notes: on its own line; an older one of the same airport is replaced
TEST_CASE("flight plan: METARs into the notes (108 fix1)")
{
  std::string notes;
  mx::flightplan::put_metar_in_notes_cai(notes, "XAAA 301853Z 27010KT CAVOK 10/05 Q1013");
  CHECK(notes == "XAAA 301853Z 27010KT CAVOK 10/05 Q1013");
  notes = "Expect runway 28L.\nXAAA 301753Z 26008KT CAVOK 09/05 Q1012\nCall ground on 121.9";
  mx::flightplan::put_metar_in_notes_cai(notes, "XAAA 301853Z 27010KT CAVOK 10/05 Q1013");
  CHECK(notes == "Expect runway 28L.\nCall ground on 121.9\nXAAA 301853Z 27010KT CAVOK 10/05 Q1013");
  mx::flightplan::put_metar_in_notes_cai(notes, "XCCC 301853Z 18005KT 9999 FEW030 12/07 Q1015");   // another airport: added
  CHECK(notes.find("XAAA 301853Z") != std::string::npos);
  CHECK(notes.find("XCCC 301853Z") != std::string::npos);
  const std::string before = notes;
  mx::flightplan::put_metar_in_notes_cai(notes, "");             // nothing
  mx::flightplan::put_metar_in_notes_cai(notes, "not a metar");  // nothing
  CHECK(notes == before);
}

// 108 fix3: SIDs and STARs by their names (ICAO Annex 11, Appendix 3: basic indicator, validity
// digit, route letter), when the navigation data does not have them (another AIRAC, not read yet)
TEST_CASE("flight plan: SID / STAR by their names (108 fix3)")
{
  CHECK(procedure_basic_indicator_cai("MINNE5") == "MINNE");
  CHECK(procedure_basic_indicator_cai("BDEGA4") == "BDEGA");
  CHECK(procedure_basic_indicator_cai("LUGEN1N") == "LUGEN");
  CHECK(procedure_basic_indicator_cai("LUGEN1I").empty());   // I and O are never route letters
  CHECK(procedure_basic_indicator_cai("Q1").empty());
  CHECK(procedure_basic_indicator_cai("ETCHY").empty());
  CHECK(procedure_basic_indicator_cai("J501").empty());

  // the named points are fixes the data knows; the procedures are not known
  place_finder finder;
  finder.places = [](const std::string& ident) {
    std::vector<place_candidate> out;
    if (ident == "MINNE")
      out.push_back({ "MINNE", point_kind::fix, 44.9, -120.0, "XX", "" });
    if (ident == "EASON")
      out.push_back({ "EASON", point_kind::fix, 44.7, -120.0, "XX", "" });
    if (ident == "ETCHY")
      out.push_back({ "ETCHY", point_kind::fix, 44.0, -120.0, "XX", "" });
    if (ident == "MLBEC")
      out.push_back({ "MLBEC", point_kind::fix, 43.5, -120.0, "XX", "" });
    if (ident == "BDEGA")
      out.push_back({ "BDEGA", point_kind::fix, 43.2, -120.0, "XX", "" });
    if (ident == "AK5")
      out.push_back({ "AK5", point_kind::airport, 44.5, -120.0, "", "A small field" });
    return out;
  };
  finder.procedure = [](const std::string&, const std::string&, bool) -> std::optional<procedure_info> { return std::nullopt; };

  for (const char* text : { "MINNE5 EASON Q1 ETCHY DCT MLBEC BDEGA4", "MINNE5.EASON Q1 ETCHY DCT MLBEC.BDEGA4", "XAAA/28L MINNE5 EASON ETCHY MLBEC BDEGA4 XBBB/21" })
  {
    CAPTURE(text);
    const auto route = parse_route_cai(text, k_from, k_to, finder);
    CHECK_FALSE(route.has_problems_cai());   // nothing "not found"
    CHECK(route.sid == "MINNE5");
    CHECK_FALSE(route.sid_checked);
    CHECK(route.star == "BDEGA4");
    CHECK_FALSE(route.star_checked);
    std::string idents;
    for (const auto& p : route.points)
      idents += p.ident + " ";
    CHECK(idents == "XAAA MINNE EASON ETCHY MLBEC BDEGA XBBB ");
    // the .fms: no SID / STAR lines (X-Plane would not find them); the points as waypoints
    flight_plan plan;
    plan.from = { "XAAA", "28L" };
    plan.to   = { "XBBB", "21" };
    const std::string fms = fms_text_cai(plan, route, "2612");
    CHECK(fms.find("SID ") == std::string::npos);
    CHECK(fms.find("STAR ") == std::string::npos);
    CHECK(fms.find(" MINNE DRCT") != std::string::npos);
    CHECK(fms.find(" BDEGA DRCT") != std::string::npos);
  }
  // a place shaped as a name stays a place
  const auto field = parse_route_cai("AK5 ETCHY", k_from, k_to, finder);
  CHECK(field.sid.empty());
  REQUIRE(field.points.size() == 4);
  CHECK(field.points[1].ident == "AK5");
  // with the data: checked, and no extra point for the name
  place_finder with_data = finder;
  with_data.procedure    = [](const std::string& airport, const std::string& name, bool departure) -> std::optional<procedure_info> {
    if (departure && airport == "XAAA" && name == "MINNE5")
      return procedure_info{ "MINNE5", { "EASON" }, {} };
    return std::nullopt;
  };
  const auto checked = parse_route_cai("MINNE5 EASON ETCHY", k_from, k_to, with_data);
  CHECK(checked.sid_checked);
  CHECK(checked.sid_transition == "EASON");
  for (const auto& p : checked.points)
    CHECK(p.ident != "MINNE");
}

// 108 fix4: how each word is read, the "Read as" parts, and the data's procedure at the same point
TEST_CASE("flight plan: Read as, and the data's revision of a SID / STAR (108 fix4)")
{
  place_finder finder;
  finder.places = [](const std::string& ident) {
    std::vector<place_candidate> out;
    for (const char* known : { "MINNE", "EASON", "ETCHY", "MLBEC", "BDEGA" })
      if (ident == known)
        out.push_back({ ident, point_kind::fix, 44.0, -120.0, "XX", "" });
    return out;
  };
  finder.procedure        = [](const std::string&, const std::string&, bool) -> std::optional<procedure_info> { return std::nullopt; };
  finder.procedures_named = [](const std::string& airport, const std::string& basic, bool departure) {
    std::vector<std::string> names;
    if (departure && airport == "XAAA" && basic == "MINNE")
      names = { "MINNE6" };
    return names;
  };
  const std::string text  = "MINNE5 EASON Q1 ETCHY DCT ZZZZZ MLBEC BDEGA4";
  const auto        route = parse_route_cai(text, k_from, k_to, finder);
  REQUIRE(route.words.size() == 8);
  CHECK(route.words[0].reading == word_reading::sid_by_name);
  CHECK(route.words[0].detail == "MINNE");
  CHECK(route.words[2].reading == word_reading::airway);
  CHECK(route.words[4].reading == word_reading::direct);
  CHECK(route.words[5].reading == word_reading::not_found);
  CHECK(route.words[7].reading == word_reading::star_by_name);
  CHECK(route.sid_in_data == "MINNE6");
  CHECK(route.star_in_data.empty());

  const auto parts = read_as_parts_cai(route, "XAAA", "XBBB");
  std::string line;
  for (const auto& part : parts)
    line += (part.bold ? "*" : "") + part.text + (part.problem ? "!" : "") + " | ";
  CHECK(line == "XAAA | *SID MINNE5 | (by its name, ends at MINNE) | EASON | Q1 (airway, not followed yet) | ETCHY | ZZZZZ (not found)! | "
                "MLBEC | *STAR BDEGA4 | (by its name, begins at BDEGA) | XBBB | ");
  // "Use MINNE6": only that word changes
  CHECK(replace_word_cai(text, route.words[0], "MINNE6") == "MINNE6 EASON Q1 ETCHY DCT ZZZZZ MLBEC BDEGA4");
  const auto dotted = parse_route_cai("MINNE5.EASON ETCHY", k_from, k_to, finder);
  CHECK(replace_word_cai("MINNE5.EASON ETCHY", dotted.words[0], "MINNE6") == "MINNE6.EASON ETCHY");
}

// 108 fix5: a METAR with line breaks inside (as SimBrief's) goes in on one line
TEST_CASE("flight plan: a METAR on one line in the notes (108 fix5)")
{
  std::string notes = "Expect 28L.";
  mx::flightplan::put_metar_in_notes_cai(notes, "XAAA 301853Z 20012G23KT 10SM SCT027 OVC041 08/04 A2931 RMK\nAO2 PK WND  20028/2123\r\n");
  CHECK(notes == "Expect 28L.\nXAAA 301853Z 20012G23KT 10SM SCT027 OVC041 08/04 A2931 RMK AO2 PK WND 20028/2123");
}

// build 115: an airway of the route text, followed (the caller's airway data: invented here)
TEST_CASE("flight plan: airways are followed (115)")
{
  auto finder   = test_finder_cai();
  finder.airway = [](const std::string& airway, const place_candidate& entry, const std::string& exit_ident) {
    airway_follow_result result;
    if (airway == "Q1" && entry.ident == "FIXAA" && exit_ident == "FIXBB")
    {
      result.status = airway_follow::ok;
      result.fixes  = { { "MIDDL", point_kind::fix, 44.4, -120.15, "XX", "" }, { "FIXBB", point_kind::fix, 44.0, -120.2, "XX", "" } };
    }
    else if (airway == "Q1")
      result.status = airway_follow::exit_not_on;
    else if (airway == "J5")
      result.status = airway_follow::wrong_way;
    else
      result.status = airway_follow::unknown_airway;
    return result;
  };

  SUBCASE("the fixes in between, with the airway as their way")
  {
    const auto route = parse_route_cai("FIXAA Q1 FIXBB DCT VORC", k_from, k_to, finder);
    REQUIRE(route.points.size() == 6);   // From, FIXAA, MIDDL, FIXBB, VORC, To
    CHECK(route.points[2].ident == "MIDDL");
    CHECK(route.points[2].via == "Q1");
    CHECK(route.points[2].word == 1);    // the airway's word
    CHECK(route.points[3].ident == "FIXBB");
    CHECK(route.points[3].via == "Q1");
    CHECK(route.points[4].via == k_via_direct);
    CHECK_FALSE(route.has_problems_cai());
    CHECK(route.notes.empty());
    const auto parts = read_as_parts_cai(route, "XAAA", "XBBB");
    CHECK(std::any_of(parts.begin(), parts.end(), [](const read_part& p) { return p.text == "Q1 (airway, 1 fix between)" && !p.problem; }));
  }
  SUBCASE("an airway that does not join, one way, not in the data")
  {
    auto route = parse_route_cai("FIXAA Q1 VORC", k_from, k_to, finder);
    CHECK(route.has_problems_cai());
    REQUIRE(route.notes.size() == 1);
    CHECK(route.notes[0].text == "Q1: does not join FIXAA and VORC");
    CHECK(route.points.size() == 4);   // the line goes direct
    route = parse_route_cai("FIXAA J5 VORC", k_from, k_to, finder);
    REQUIRE(route.notes.size() == 1);
    CHECK(route.notes[0].text.find("one way only") != std::string::npos);
    route = parse_route_cai("FIXAA UX9 VORC", k_from, k_to, finder);
    REQUIRE(route.notes.size() == 1);
    CHECK(route.notes[0].text == "UX9: no airway of that name in the navigation data");
    const auto parts = read_as_parts_cai(route, "XAAA", "XBBB");
    CHECK(std::any_of(parts.begin(), parts.end(), [](const read_part& p) { return p.text == "UX9 (airway, not in the data)" && p.problem; }));
  }
  SUBCASE("the FMS file names the airway for each of its fixes")
  {
    flight_plan plan;
    plan.from      = { "XAAA", "10L" };
    plan.to        = { "XBBB", "28R" };
    plan.cruise_ft = 9000;
    const auto text = fms_text_cai(plan, parse_route_cai("FIXAA Q1 FIXBB", k_from, k_to, finder), "2406");
    CHECK(text.find("11 MIDDL Q1 9000.000000 44.400000 -120.150000\n") != std::string::npos);
    CHECK(text.find("11 FIXBB Q1 9000.000000 44.000000 -120.200000\n") != std::string::npos);
  }
}

// 116 fix1: "VECTORS" (ATC's radar vectors on / off the airways); a SID / STAR for a runway
TEST_CASE("flight plan: radar vectors, and a procedure for a runway (116 fix1)")
{
  const auto route = parse_route_cai("VECTORS FIXAA DCT FIXBB VECTORS", k_from, k_to, test_finder_cai());
  REQUIRE(route.points.size() == 4);   // From, FIXAA, FIXBB, To: the vectors go direct
  CHECK_FALSE(route.has_problems_cai());
  CHECK(route.words[0].reading == word_reading::vectors);
  CHECK(route.words[4].reading == word_reading::vectors);
  const auto parts = read_as_parts_cai(route, "XAAA", "XBBB");
  CHECK(std::count_if(parts.begin(), parts.end(), [](const read_part& p) { return p.text == "radar vectors (ATC)"; }) == 2);
  flight_plan plan;
  plan.from = { "XAAA", "10L" };
  plan.to   = { "XBBB", "28R" };
  const auto text = fms_text_cai(plan, route, "2406");
  CHECK(text.find("VECTORS") == std::string::npos);   // not a waypoint
  procedure_info sid{ "ALPHA1", {}, { "RW10L", "RW10R" } };
  CHECK(procedure_serves_runway_cai(sid, "10L"));
  CHECK_FALSE(procedure_serves_runway_cai(sid, "28R"));
  CHECK(procedure_serves_runway_cai(sid, ""));
  CHECK(procedure_serves_runway_cai(procedure_info{ "ALL1", {}, {} }, "28R"));   // every runway
}

// 116 fix3: the runway for a route: the procedure's, the wind's, else the one most aligned
TEST_CASE("flight plan: picking the runway for a route (116 fix3)")
{
  const std::vector<std::string> ends = { "10L", "10R", "28L", "28R", "01" };
  CHECK(runway_heading_cai("28R").value_or(0) == 280);
  CHECK(runway_heading_cai("01").value_or(0) == 10);
  CHECK_FALSE(runway_heading_cai("H1").has_value());
  // a wind from 270 at 12 kt: a 28
  CHECK(pick_runway_cai(ends, {}, metar_wind{ 270, 12 }, 90.0).rfind("28", 0) == 0);
  // the SID serves only 10L / 10R: the best of those (the wind is a tailwind for both: still one of them)
  const auto sid_pick = pick_runway_cai(ends, { "10L", "10R" }, metar_wind{ 270, 12 }, 90.0);
  CHECK((sid_pick == "10L" || sid_pick == "10R"));
  // calm: the one most aligned with the course (020: runway 01)
  CHECK(pick_runway_cai(ends, {}, metar_wind{ 270, 2 }, 20.0) == "01");
  CHECK(pick_runway_cai(ends, {}, std::nullopt, 95.0).rfind("10", 0) == 0);
  CHECK(pick_runway_cai(ends, { "36" }, std::nullopt, 95.0).empty());   // none allowed there
  // a weather set's surface wind (m/s: 1.028889 = 2 kt), and a calm one (a negative speed)
  const auto wind = set_surface_wind_cai({ { "sim/weather/region/wind_direction_degt", "180.,225." }, { "sim/weather/region/wind_speed_msc", "1.028889,2.05" } });
  REQUIRE(wind);
  CHECK(wind->dir_deg == 180);
  CHECK(wind->speed_kt == 2);
  CHECK(set_surface_wind_cai({ { "sim/weather/region/wind_direction_degt", "0." }, { "sim/weather/region/wind_speed_msc", "-0.514444" } })->speed_kt == 0);
  CHECK_FALSE(set_surface_wind_cai({}).has_value());
}
