// =====================================================================================
// tests/test_ui_flight_plan.cpp
// Developer: Snagar.Dev
//
// Build 103: the Flight plan page in the UI harness, with invented airports and fixes:
// the plan, the route words and their notes, Save / the list / Load / delete, the X-Plane FMS
// export, current.json, and the in-flight state (locked buttons, the next waypoint).
// With MX_UI_SNAPSHOT_DIR set, the pages are saved as pictures.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <thread>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/settings/settings.hpp"
#include "ui/user/flight_plan_page.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/advanced_panel.hpp"
#include <imgui_internal.h>
#include "ui_harness.hpp"
#include "ui_snapshot.hpp"

namespace
{

namespace fp = mx::flightplan;

struct fake_world
{
  std::filesystem::path folder;
  bool                  flying{ false };
  std::pair<double, double> plane{ 44.5, -120.15 };
  double                now{ 0.0 };
  std::size_t           map_points{ 0 };
  std::vector<std::pair<double, double>> map_fit;   // 103 fix3: what the map was asked to show
  int                   map_fits{ 0 };
  bool                  map_compact{ false };   // 104
  float                 map_h{ 0.0f };          // 108 fix8: the map's height on screen
  std::string           simbrief_asked_id;      // 107
  std::optional<fp::plan_mission_request> build_asked;   // 108
  bool                  jet{ false };            // 116
  std::optional<int>    mora_ft;                 // 116 fix1
  std::optional<mx::ui::flight_plan_services::plane_airport> here;   // 116 fix4
  std::optional<fp::ifr_request> ifr_asked;      // 116
  std::string           ifr_runways;             // 116: "departure/arrival"
};

// 107: SimBrief's JSON shape, invented values
const char* k_simbrief_answer = R"({
  "fetch": { "userid": "4242", "status": "Success" },
  "params": { "user_id": "4242", "airac": "0000", "units": "lbs", "time_generated": "1798150527" },
  "general": { "icao_airline": "XAL", "flight_number": "7", "route": "ALPHA1 FIXAA Q1 FIXBB DCT VORC", "initial_altitude": "21000", "costindex": "30" },
  "origin": { "icao_code": "XAAA", "plan_rwy": "28R" },
  "destination": { "icao_code": "XBBB", "plan_rwy": "21" },
  "alternate": { "icao_code": "XCCC", "plan_rwy": "17" },
  "navlog": { "fix": [ { "ident": "TOC", "wind_dir": "270", "wind_spd": "45", "oat": "-20", "oat_isa_dev": "-3" } ] },
  "aircraft": { "icaocode": "C208", "name": "CARAVAN", "reg": "N208XX" },
  "fuel": { "plan_ramp": "1500", "enroute_burn": "900", "reserve": "300" },
  "weights": { "payload": "2000", "est_tow": "8500" },
  "times": { "sched_out": "1797800100" },
  "weather": { "orig_metar": "XAAA 301200Z 27012KT 10SM FEW040 10/05 A3001", "dest_metar": {}, "altn_metar": {} }
})";

mx::ui::flight_plan_services fake_services_cai(fake_world& world)
{
  mx::ui::flight_plan_services s;
  s.airport = [](const std::string& icao) -> std::optional<mx::ui::plan_airport_info> {
    if (icao == "XAAA")
      return mx::ui::plan_airport_info{ "XAAA", "Alpha Field", 45.0, -120.0, { "10L", "10R", "28L", "28R" } };
    if (icao == "XBBB")
      return mx::ui::plan_airport_info{ "XBBB", "Bravo Field", 43.0, -120.0, { "03", "21" } };
    if (icao == "XCCC")
      return mx::ui::plan_airport_info{ "XCCC", "Charlie Field", 44.0, -119.0, { "17", "35" } };
    if (icao == "XDDD")   // 106: on the way from XAAA to XBBB
      return mx::ui::plan_airport_info{ "XDDD", "Delta Field", 44.0, -120.05, { "18", "36" }, 2000 };
    return std::nullopt;
  };
  s.finder.places = [](const std::string& ident) {
    std::vector<fp::place_candidate> out;
    if (ident == "FIXAA")
      out.push_back({ "FIXAA", fp::point_kind::fix, 44.8, -120.1, "XX", "" });
    if (ident == "FIXBB")
      out.push_back({ "FIXBB", fp::point_kind::fix, 44.0, -120.2, "XX", "" });
    if (ident == "VORC")
      out.push_back({ "VORC", fp::point_kind::vor, 43.5, -120.0, "XX", "Charlie" });
    if (ident == "NDBQ")
      out.push_back({ "NDBQ", fp::point_kind::ndb, 44.3, -120.1, "XX", "Quebec" });
    return out;
  };
  s.finder.procedure = [](const std::string& airport, const std::string& name, bool departure) -> std::optional<fp::procedure_info> {
    if (departure && airport == "XAAA" && name == "ALPHA1")
      return fp::procedure_info{ "ALPHA1", { "FIXAA" }, { "RW10L", "RW10R" } };   // 116 fix1: its runways
    return std::nullopt;
  };
  s.nav_ready    = [] { return true; };
  s.nav_busy     = [] { return false; };
  s.nav_source   = [] { return std::string("Navigation data: test data, AIRAC 0000"); };
  s.airac        = [] { return std::string("0000"); };
  s.metar        = [](const std::string& icao) { return icao == "XAAA" ? std::string("XAAA 301200Z 27012KT 10SM FEW040 10/05 A3001") : std::string{}; };
  s.plans_folder = [&world] { return world.folder / "flight_plans"; };
  s.fms_folder   = [&world] { return world.folder / "FMS plans"; };
  s.plane_name   = [] { return std::string("Test plane (T1)"); };
  s.in_flight    = [&world] { return world.flying; };
  s.airborne     = [&world] { return world.flying; };
  s.plane_at     = [&world]() -> std::optional<std::pair<double, double>> { return world.plane; };
  s.now_sec      = [&world] { return world.now; };
  s.time_text    = [] { return std::string("Sim 12:00Z"); };
  // 106: VFR: invented navaids and airports between XAAA (45N) and XBBB (43N)
  s.vfr_finder = []() -> mx::ui::flight_plan_services::vfr_search_fn {
    return [](const std::vector<fp::vfr_box>&, const std::atomic<bool>*) {
      return std::vector<fp::vfr_candidate>{
        { "NDBQ", fp::point_kind::ndb, 44.3, -120.1, false, 0 },
        { "VORC", fp::point_kind::vor, 43.5, -120.0, false, 0 },
        { "FIXAA", fp::point_kind::fix, 44.8, -120.1, false, 0 },   // never in VFR
        { "XDDD", fp::point_kind::airport, 44.0, -120.05, true, 2000 },
      };
    };
  };
  s.helicopter         = [] { return false; };
  // 116: IFR: an invented answer, two options (the request is kept)
  s.ifr_plane  = [&world] { return world.jet ? fp::ifr_plane::jet : fp::ifr_plane::piston; };
  s.airport_here = [&world] { return world.here; };   // 116 fix4
  s.highest_mora = [&world](double, double, double, double) { return world.mora_ft; };
  s.ifr_finder = [&world](const fp::ifr_request& request, const std::string& departure_runway,
                          const std::string& arrival_runway) -> mx::ui::flight_plan_services::ifr_search_fn {
    world.ifr_asked   = request;
    world.ifr_runways = departure_runway + "/" + arrival_runway;
    return [](const std::atomic<bool>*) {
      fp::ifr_result result;
      result.outcome = fp::ifr_outcome::found;
      fp::ifr_option first;
      first.style      = fp::k_ifr_style_low;
      first.way        = fp::k_ifr_way_direct;
      first.route_text = "FIXAA Q1 FIXBB";
      first.length_nm  = 130.0;
      first.airways    = 1;
      fp::ifr_option second = first;
      second.route_text     = "FIXAA DCT VORC";
      second.length_nm      = 150.0;
      result.options        = { first, second };
      return result;
    };
  };
  // 108: Build a mission: the request is kept; a file "is written"
  s.build_mission = [&world](const fp::plan_mission_request& request) {
    world.build_asked = request;
    mx::ui::plan_build_answer answer;
    if (request.plan.to.icao == "XCCC")
    {
      answer.error = "XCCC is not an airport in the database.";
      return answer;
    }
    answer.file      = world.folder / "random" / "mission" / "flight_plan.json";
    answer.park_text = "XBBB ramp A1";
    return answer;
  };
  // 107: SimBrief: an invented answer (never a real pilot's file)
  s.simbrief_fetch = [&world](const std::string& pilot_id, const std::atomic<bool>*) {
    world.simbrief_asked_id = pilot_id;
    mx::ui::simbrief_answer answer;
    answer.ok   = pilot_id == "4242";
    answer.body = answer.ok ? std::string(k_simbrief_answer) : std::string(R"({ "fetch": { "status": "Error: Unknown UserID" } })");
    return answer;
  };
  s.magnetic_variation = [](double, double) -> std::optional<double> { return 0.0; };
  s.map_fit = [&world](const std::vector<std::pair<double, double>>& points) {
    world.map_fit = points;
    ++world.map_fits;
  };
  // the map: a grey area with the route's points as dots (the real one is the map panel)
  s.draw_map = [&world](const std::vector<mx::ui::plan_map_point>& route, bool compact) {
    world.map_points  = route.size();
    world.map_compact = compact;
    const ImVec2 at   = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    world.map_h       = size.y;
    ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), IM_COL32(200, 215, 230, 255));
    for (std::size_t i = 0; i < route.size(); ++i)
    {
      const ImVec2 p(at.x + size.x * 0.5f + static_cast<float>((route[i].lon + 120.0) * 300.0),
                     at.y + size.y * 0.1f + static_cast<float>((45.0 - route[i].lat) * 150.0));
      ImGui::GetWindowDrawList()->AddCircleFilled(p, route[i].next ? 7.0f : 4.0f, route[i].next ? IM_COL32(40, 160, 60, 255) : IM_COL32(200, 50, 140, 255));
    }
    ImGui::Dummy(size);
  };
  return s;
}

void snapshot_cai(const char* name)
{
  const auto dir = mx::test::snapshot_dir_cai();
  if (!dir.empty())
    CHECK(mx::test::write_snapshot_cai(std::filesystem::path(dir) / (std::string(name) + ".ppm")));
}

} // namespace

TEST_CASE("ui: the Flight plan page (103)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data      settings;
  mx::ui::flight_plan_page_cai     page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui([&page] {
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(view->WorkSize);
    ImGui::Begin("##plan", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    page.ui_draw_cai();
    ImGui::End();
  });
  ui.frames(2);
  snapshot_cai("flight_plan_1_empty");

  // a plan: From / To / Alternate, a route with a SID, an airway, a map point and a word not found
  fp::flight_plan plan;
  plan.from      = { "XAAA", "28L" };
  plan.to        = { "XBBB", "21" };
  plan.alternate = { "XCCC", "" };
  plan.route     = "ALPHA1 FIXAA Q1 FIXBB DCT 43.800N/120.300W NOWHERE VORC";
  plan.cruise_ft = 9500;
  page.set_plan_cai(plan);
  ui.frames(3);
  CHECK(page.route_cai().sid == "ALPHA1");
  CHECK(page.route_cai().has_problems_cai());   // NOWHERE
  CHECK(page.route_cai().points.size() == 6);   // From, FIXAA, FIXBB, map point, VORC, To
  snapshot_cai("flight_plan_2_plan");

  // fixed: no problems
  page.set_route_text_cai("ALPHA1 FIXAA Q1 FIXBB DCT 43.800N/120.300W VORC");
  ui.frames(2);
  CHECK_FALSE(page.route_cai().has_problems_cai());

  // current.json: written a little after the last change
  world.now += mx::ui::k_plan_autosave_sec + 0.5;
  ui.frames(2);
  CHECK(std::filesystem::exists(fp::plan_file_cai(world.folder / "flight_plans", fp::k_current_plan_name)));

  // Save, the X-Plane FMS export, the list
  CHECK(page.save_as_cai("Morning run"));
  CHECK(page.saved_name_cai() == "Morning run");
  CHECK(page.export_fms_cai());
  CHECK(std::filesystem::exists(world.folder / "FMS plans" / "Morning run.fms"));
  CHECK_FALSE(page.save_as_cai("current"));
  page.show_list_cai(true);
  ui.frames(2);
  snapshot_cai("flight_plan_3_list");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(mx::test::k_harness_width, mx::test::k_harness_height * 0.5f), 16.0f);   // 103 fix4
  CHECK(ui.id_conflicts() == 0);
  page.show_list_cai(false);

  // a new page reads current.json back
  {
    mx::ui::flight_plan_page_cai again(settings, fake_services_cai(world));
    CHECK(again.plan_cai().from.icao == "XAAA");
    CHECK(again.plan_cai().route == page.plan_cai().route);
  }

  // in flight: the next waypoint is lit (the plane is between FIXAA and FIXBB)
  world.flying = true;
  settings.plan_route_lines = true;
  ui.frames(3);
  REQUIRE(page.next_point_cai().has_value());
  CHECK(page.route_cai().points[*page.next_point_cai()].ident == "FIXBB");
  snapshot_cai("flight_plan_4_in_flight");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(mx::test::k_harness_width, mx::test::k_harness_height * 0.6f), 16.0f);
  CHECK(ui.id_conflicts() == 0);

  // the map on: the route goes to it; picks from the map change the plan
  world.flying = false;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  ui.frames(2);
  CHECK(world.map_points == page.route_cai().points.size());
  // 103 fix3: the map opened on the plane (once, not every frame)
  CHECK(world.map_fits == 1);
  REQUIRE(world.map_fit.size() == 2);
  CHECK((world.map_fit[0].first + world.map_fit[1].first) * 0.5 == doctest::Approx(world.plane.first));
  CHECK((world.map_fit[0].second + world.map_fit[1].second) * 0.5 == doctest::Approx(world.plane.second));
  page.pick_airport_cai(mx::ui::plan_pick::alternate, "xbbb");
  CHECK(page.plan_cai().alternate.icao == "XBBB");
  page.add_word_cai("44.100N/119.900W");
  CHECK(page.plan_cai().route.substr(page.plan_cai().route.size() - 16) == "44.100N/119.900W");
  page.pick_airport_cai(mx::ui::plan_pick::waypoint, "XCCC");
  CHECK(page.route_cai().points[page.route_cai().points.size() - 2].ident == "XCCC");
  ui.frames(2);
  snapshot_cai("flight_plan_5_map");
  page.set_map_mode_cai(mx::settings::k_plan_map_wide);
  ui.frames(2);
  snapshot_cai("flight_plan_6_map_focus");
  std::filesystem::remove_all(world.folder, error);
}

// 103 fix3: "Auto" runways (from the METAR's wind), the FMS export, and the page in a small
// Mission-X window (about the size of the plugin's default window, without the rail)
TEST_CASE("ui: the Flight plan page in a small window, Auto runways (103 fix3)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_small";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data  settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  static constexpr float       k_small_width  = 820.0f;
  static constexpr float       k_small_height = 500.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_small", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_small_width, k_small_height));

  fp::flight_plan plan;
  plan.from  = { "XAAA", "" };   // Auto: the wind (270 at 12 kt) picks a 28
  plan.to    = { "XBBB", "" };   // no METAR: no runway
  plan.route = "ALPHA1 FIXAA FIXBB VORC";
  page.set_plan_cai(plan);
  ui.frames(3);
  snapshot_cai("flight_plan_7_small");
  CHECK(page.export_fms_cai());
  std::ifstream fms(world.folder / "FMS plans" / "XAAAXBBB.fms");
  const std::string text((std::istreambuf_iterator<char>(fms)), std::istreambuf_iterator<char>());
  CHECK(text.find("DEPRWY RW28") != std::string::npos);
  CHECK(text.find("DESRWY") == std::string::npos);
  CHECK(page.plan_cai().from.runway.empty());   // the plan keeps "Auto"

  // 103 fix4: no two items with one ID (the toolbar's Save and the Save row's Save had one)
  page.open_save_row_cai();
  ui.frames(2);
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);

  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  ui.frames(3);
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  snapshot_cai("flight_plan_8_small_map");
  CHECK(world.map_compact);   // 104: beside the plan: the smaller airport card
  page.set_map_mode_cai(mx::settings::k_plan_map_wide);
  ui.frames(2);
  CHECK(world.map_compact);   // 105: in every mode of this page
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  snapshot_cai("flight_plan_9_small_map_wide");
  // 105: full screen: no toolbar, one line of ends; Esc (leave_full_screen_cai) goes back to Wide
  page.set_map_mode_cai(mx::settings::k_plan_map_full);
  ui.frames(3);
  CHECK(page.full_screen_cai());
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  snapshot_cai("flight_plan_11_small_map_full");
  // 114 fix3: the three boxes and "Exit full screen" on one line in the smallest window; the
  // widths worked out from the font are the drawn ones
  CHECK_FALSE(page.ends_wrapped_cai());
  CHECK(page.drawn_end_box_width_cai(0) == doctest::Approx(mx::ui::flight_plan_page_cai::end_box_width_cai("Departure", true)).epsilon(0.02));
  CHECK(page.drawn_end_box_width_cai(1) == doctest::Approx(mx::ui::flight_plan_page_cai::end_box_width_cai("Arrival")).epsilon(0.02));
  CHECK(page.drawn_end_box_width_cai(2) == doctest::Approx(mx::ui::flight_plan_page_cai::end_box_width_cai("Alt")).epsilon(0.02));
  {
    const float gap   = ImGui::GetStyle().ItemSpacing.x;
    const float boxes = page.drawn_end_box_width_cai(0) + page.drawn_end_box_width_cai(1) + page.drawn_end_box_width_cai(2) + gap * 3.0f;
    const float exit  = ImGui::CalcTextSize(ICON_FA_COMPRESS_ARROWS_ALT " Exit full screen").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    CHECK(boxes + exit <= 780.0f);   // the plugin's small window, less the folded rail
  }
  CHECK(page.leave_full_screen_cai());
  CHECK(settings.plan_map_mode == mx::settings::k_plan_map_wide);
  CHECK_FALSE(page.leave_full_screen_cai());
  CHECK(page.summary_cai().find("XAAA") == 0);
  std::filesystem::remove_all(world.folder, error);
}

// 104: a narrow column (the map beside it): the stages as a drop-down list; the stage chosen
// there stays chosen when the tabs come back
TEST_CASE("ui: the Flight plan stages as a list in a narrow column (104)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_narrow";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data  settings;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  static constexpr float       k_narrow_width  = 600.0f;
  static constexpr float       k_narrow_height = 520.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_narrow", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_narrow_width, k_narrow_height));
  fp::flight_plan plan;
  plan.from = { "XAAA", "" };
  plan.to   = { "XBBB", "" };
  page.set_plan_cai(plan);
  ui.frames(3);
  CHECK_FALSE(page.stage_tabs_cai());
  page.set_stage_cai(2);
  ui.frames(2);
  snapshot_cai("flight_plan_10_narrow_list");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_narrow_width, k_narrow_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  settings.plan_map_mode = mx::settings::k_plan_map_off;   // the whole width: tabs, still on Descent
  ui.frames(3);
  CHECK(page.stage_tabs_cai());
  CHECK(page.stage_cai() == 2);
  std::filesystem::remove_all(world.folder, error);
}

// 106: Make it for me: VFR: two options; the first fills the route (and the empty cruise
// altitude: westbound... here southbound 180: even thousands + 500); the other card switches
TEST_CASE("ui: the Flight plan page: VFR options (106)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_vfr";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data settings;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  static constexpr float       k_small_width  = 820.0f;
  static constexpr float       k_small_height = 500.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_vfr", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_small_width, k_small_height));
  fp::flight_plan plan;
  plan.from  = { "XAAA", "" };
  plan.to    = { "XBBB", "" };
  plan.route = "FIXAA";   // typed by hand: "Back to your route" keeps it
  page.set_plan_cai(plan);
  ui.frames(2);
  REQUIRE(page.start_vfr_cai());
  for (int i = 0; i < 500 && page.vfr_busy_cai(); ++i)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    ui.frames(1);
  }
  REQUIRE_FALSE(page.vfr_busy_cai());
  REQUIRE(page.vfr_options_cai().size() == 2);
  CHECK(page.plan_cai().route == "NDBQ VORC");
  CHECK(page.plan_cai().kind == std::string(fp::k_kind_vfr));
  CHECK(page.plan_cai().cruise_ft == 4500);   // 180 degrees: west of 180 counts as even; no field above 0 ft
  CHECK_FALSE(page.route_cai().has_problems_cai());
  // 116 fix3: the Auto runways got real ones: XAAA by its METAR's wind (270), XBBB (no wind
  // known) the one most aligned with the arrival (south: 21)
  CHECK(page.plan_cai().from.runway.rfind("28", 0) == 0);
  CHECK(page.plan_cai().to.runway == "21");
  ui.frames(2);
  CHECK(world.map_points > page.route_cai().points.size());   // the other option's faint line
  snapshot_cai("flight_plan_12_vfr");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);

  page.choose_vfr_cai(1);
  ui.frames(2);
  CHECK(page.plan_cai().route == "XDDD");
  CHECK(page.plan_cai().to.runway == "21");   // chosen by the plan: it follows the route (still south)
  CHECK(page.plan_cai().cruise_ft == 4500);   // a cruise altitude that is set stays
  CHECK(page.suggested_cruise_ft_cai() == 6500);   // XDDD at 2 000 ft: 5 000 needed, even + 500

  // 116 fix3: the pilot's runway stays when a route is made
  {
    auto own        = page.plan_cai();
    own.from.runway = "10L";
    own.to.runway   = "";
    page.set_plan_cai(own);
    page.choose_vfr_cai(0);
    CHECK(page.plan_cai().from.runway == "10L");
    CHECK(page.plan_cai().to.runway == "21");
  }
  // Cancel at once: nothing changes
  page.set_route_text_cai("FIXAA");
  REQUIRE(page.start_vfr_cai());
  page.cancel_vfr_cai();
  CHECK_FALSE(page.vfr_busy_cai());
  CHECK(page.plan_cai().route == "FIXAA");
  std::filesystem::remove_all(world.folder, error);
}

// 107: SimBrief: no Pilot ID -> the row; a plan not saved -> "replace?" first; the plan fills
// the page; a wrong Pilot ID -> SimBrief's reason, the plan stays
TEST_CASE("ui: the Flight plan page: SimBrief (107)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_sb";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  static constexpr float       k_small_width  = 820.0f;
  static constexpr float       k_small_height = 500.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_sb", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_small_width, k_small_height));
  auto lmbda_wait = [&] {
    for (int i = 0; i < 500 && page.simbrief_busy_cai(); ++i)
    {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      ui.frames(1);
    }
    ui.frames(2);
  };
  // no Pilot ID: the row opens (nothing is fetched)
  page.simbrief_clicked_cai();
  ui.frames(2);
  CHECK(page.simbrief_row_open_cai());
  CHECK_FALSE(page.simbrief_busy_cai());
  snapshot_cai("flight_plan_13_simbrief_row");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  page.simbrief_clicked_cai();   // closes it
  CHECK_FALSE(page.simbrief_row_open_cai());

  // a wrong Pilot ID: SimBrief's reason; the typed plan stays
  settings.simbrief_pilot_id = "1111";
  page.set_route_text_cai("FIXAA");
  page.simbrief_clicked_cai();   // a plan that is not saved: asks first
  CHECK(page.simbrief_armed_cai());
  CHECK_FALSE(page.simbrief_busy_cai());
  page.simbrief_clicked_cai();
  lmbda_wait();
  CHECK(world.simbrief_asked_id == "1111");
  CHECK(page.plan_cai().route == "FIXAA");
  CHECK(page.plan_cai().source != std::string(fp::k_source_simbrief));

  // the right one: the page is SimBrief's plan
  settings.simbrief_pilot_id = "4242";
  page.simbrief_clicked_cai();
  page.simbrief_clicked_cai();
  lmbda_wait();
  CHECK(page.plan_cai().source == std::string(fp::k_source_simbrief));
  CHECK(page.plan_cai().from.icao == "XAAA");
  CHECK(page.plan_cai().from.runway == "28R");
  CHECK(page.plan_cai().alternate.icao == "XCCC");
  CHECK(page.plan_cai().cruise_ft == 21000);
  CHECK(page.route_cai().sid == "ALPHA1");
  CHECK(page.plan_cai().simbrief.dump().find("4242") == std::string::npos);   // never the id
  CHECK(page.plan_cai().takeoff.notes.find("XAAA 301200Z") == 0);   // 108 fix1: the METAR in the notes
  CHECK(page.plan_cai().cruise.notes.find("TOC: wind 270/45, OAT -20") == 0);   // 108 fix2
  CHECK(page.plan_cai().cruise.notes.find("Cost index: 30") != std::string::npos);
  // 108 fix2: the map, when shown, goes to the fetched route (not to the plane)
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  ui.frames(2);
  CHECK(world.map_fit.size() == page.route_cai().points.size());
  settings.plan_map_mode = mx::settings::k_plan_map_off;
  page.set_stage_cai(1);   // Cruise: the SimBrief part
  ui.frames(3);
  snapshot_cai("flight_plan_14_simbrief_cruise");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  // saved and read back: the small set stays, still without the id
  CHECK(page.save_as_cai("SimBrief test"));
  std::ifstream saved(fp::plan_file_cai(world.folder / "flight_plans", "SimBrief test"));
  const std::string text((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
  CHECK(text.find("CARAVAN") != std::string::npos);
  CHECK(text.find("4242") == std::string::npos);
  std::filesystem::remove_all(world.folder, error);
}

// 108: Build a mission: the row opens from the toolbar; the start choice and the GPS go into
// the request (the runways "Auto" set, the .fms text when the GPS is on); the briefing opens;
// an error keeps the row open
TEST_CASE("ui: the Flight plan page: Build a mission (108)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_build";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);

  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  std::filesystem::path         opened;
  page.set_open_mission_cai([&opened](const std::filesystem::path& file) { opened = file; });
  static constexpr float       k_small_width  = 820.0f;
  static constexpr float       k_small_height = 500.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_build", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_small_width, k_small_height));
  // no From / To: the row does not open
  page.build_clicked_cai();
  CHECK_FALSE(page.build_row_open_cai());

  fp::flight_plan plan;
  plan.from      = { "XAAA", "" };   // Auto: the wind's 28
  plan.to        = { "XBBB", "21" };
  plan.alternate = { "XCCC", "" };
  plan.route     = "FIXAA VORC";
  page.set_plan_cai(plan);
  ui.frames(2);
  page.build_clicked_cai();
  CHECK(page.build_row_open_cai());
  page.set_build_start_cai(fp::plan_start::plane_position);
  page.set_build_gps_cai(true);
  ui.frames(3);
  snapshot_cai("flight_plan_15_build_row");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);

  REQUIRE(page.build_mission_cai());
  REQUIRE(world.build_asked.has_value());
  CHECK(world.build_asked->start == fp::plan_start::plane_position);
  CHECK(world.build_asked->load_gps);
  CHECK(world.build_asked->plan.from.runway.rfind("28", 0) == 0);   // "Auto" set from the wind
  CHECK(world.build_asked->fms_text.find("1100 Version") != std::string::npos);
  CHECK(world.build_asked->route.points.size() >= 3);
  CHECK(opened.filename() == "flight_plan.json");
  CHECK_FALSE(page.build_row_open_cai());
  CHECK(page.plan_cai().from.runway.empty());   // the plan keeps "Auto"

  // an error: the row stays, nothing opens
  opened.clear();
  plan.to = { "XCCC", "" };
  page.set_plan_cai(plan);
  ui.frames(2);
  page.build_clicked_cai();
  CHECK_FALSE(page.build_mission_cai());
  CHECK(page.build_row_open_cai());
  CHECK(opened.empty());
  std::filesystem::remove_all(world.folder, error);
}

// 109: typing into the route box (the reported crash): characters, Backspace, Enter, a long route,
// with the map beside the plan and without; a SimBrief-like plan with a SID and a STAR
TEST_CASE("ui: the Flight plan page: typing the route (109)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_typing";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_typing", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from  = { "XAAA", "28L" };
  plan.to    = { "XBBB", "21" };
  plan.route = "ALPHA1 FIXAA Q1 FIXBB DCT VORC";
  page.set_plan_cai(plan);
  ui.frames(2);
  for (int round = 0; round < 2; ++round)
  {
    settings.plan_map_mode = round == 0 ? mx::settings::k_plan_map_off : mx::settings::k_plan_map_beside;
    page.edit_route_cai();
    ui.frames(3);
    ui.key(ImGuiKey_End);
    ui.type(" fixaa vorc 45.5n/122.6w");
    for (int i = 0; i < 6; ++i)
      ui.key(ImGuiKey_Backspace);
    ui.key(ImGuiKey_Enter);   // a new line in the box: read as a space
    ui.type("VORC DCT FIXBB FIXAA VORC FIXBB FIXAA VORC FIXBB FIXAA VORC FIXBB FIXAA VORC");
    ui.key(ImGuiKey_Home);
    for (int i = 0; i < 4; ++i)
      ui.key(ImGuiKey_Delete);
    ui.frames(3);
    // 108 fix1: read after a short pause in typing (or when the box is left)
    CHECK(page.route_read_pending_cai());   // typing: not read yet
    world.now += 1.0;                        // the pause
    ui.frames(2);
    CHECK_FALSE(page.route_read_pending_cai());
    CHECK(page.route_cai().points.size() > 5);
    CHECK(page.plan_cai().route.find("FIXAA VORC") != std::string::npos);
    CHECK(page.plan_cai().route.find('\n') == std::string::npos);
  }
  std::filesystem::remove_all(world.folder, error);
}

// 108 fix4: many notes stay in their own box (it scrolls): the stage tabs stay on screen
TEST_CASE("ui: the Flight plan page: the notes box under the route (108 fix4)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_reading";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_reading_test", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from  = { "XAAA", "28L" };
  plan.to    = { "XBBB", "21" };
  plan.route = "ALPHA1 FIXAA Q1 NOPE1X AAAAA BBBBB CCCCC DDDDD EEEEE FFFFF GGGGG HHHHH IIIII JJJJJ FIXBB DCT VORC BRAVO2";
  page.set_plan_cai(plan);
  ui.frames(3);
  CHECK(page.route_cai().has_problems_cai());
  snapshot_cai("flight_plan_16_reading_box");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  std::filesystem::remove_all(world.folder, error);
}

// 108 fix5: the route's three views: words, the table, edit; one button lit at a time; clicking
// elsewhere keeps editing; the table's rows (a word not found is a row); a row's click moves the map
TEST_CASE("ui: the Flight plan page: route views and the table (108 fix5)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_views";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_views", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from  = { "XAAA", "28L" };
  plan.to    = { "XBBB", "21" };
  plan.route = "ALPHA1 FIXAA Q1 NOPEX FIXBB DCT VORC BRAVO2";
  page.set_plan_cai(plan);
  ui.frames(2);

  // edit, then click elsewhere (the From label): still editing; the Edit button ends it
  page.toggle_route_edit_cai();
  ui.frames(3);
  ui.type(" ");
  ui.click(ImVec2(30.0f, 60.0f));
  CHECK(page.route_editing_cai());
  // the table: Edit ends; Edit again: the table ends
  page.toggle_route_table_cai();
  CHECK_FALSE(page.route_editing_cai());
  CHECK(settings.plan_route_lines);
  page.toggle_route_edit_cai();
  CHECK(page.route_editing_cai());
  CHECK_FALSE(settings.plan_route_lines);
  page.toggle_route_edit_cai();
  CHECK_FALSE(page.route_editing_cai());

  // the table's rows: From, the SID's transition, NOPEX (not found), FIXBB, VORC, the STAR's, To
  page.toggle_route_table_cai();
  ui.frames(3);
  snapshot_cai("flight_plan_17_route_table");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  const auto rows = page.route_table_rows_cai();
  REQUIRE(rows.size() >= 6);
  CHECK(rows.front().ident == "XAAA");
  CHECK(rows.back().ident == "XBBB");
  const auto nope = std::find_if(rows.begin(), rows.end(), [](const mx::ui::route_table_row& r) { return r.ident == "NOPEX"; });
  REQUIRE(nope != rows.end());
  CHECK_FALSE(nope->found);
  CHECK(nope->type == "not found");
  const auto fixaa = std::find_if(rows.begin(), rows.end(), [](const mx::ui::route_table_row& r) { return r.ident == "FIXAA"; });
  REQUIRE(fixaa != rows.end());
  CHECK(fixaa->via == "SID ALPHA1");
  CHECK(nope - rows.begin() > fixaa - rows.begin());   // where it was written
  // a row's click: the map goes there
  world.map_fits = 0;
  page.focus_table_row_cai(*fixaa);
  CHECK(world.map_fits == 1);
  REQUIRE(world.map_fit.size() == 2);
  CHECK((world.map_fit[0].first + world.map_fit[1].first) * 0.5 == doctest::Approx(fixaa->lat));
  page.focus_table_row_cai(*nope);   // not found: nothing
  CHECK(world.map_fits == 1);
  std::filesystem::remove_all(world.folder, error);
}

// 108 fix6: the map opens on the route when the plane is far from it; the ends in cards; notes wrap
TEST_CASE("ui: the Flight plan page: the map opens on a far route (108 fix6)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_far";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  world.plane = { 35.0, -85.5 };   // far away (another state)
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_far", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from          = { "XAAA", "28L" };
  plan.to            = { "XBBB", "21" };
  plan.route         = "FIXAA VORC";
  plan.takeoff.notes = "XAAA 301853Z 20012G23KT 10SM SCT027 BKN033 OVC041 08/04 A2931 RMK AO2 PK WND 20028/2123 SLP924 P0000 T00830044";
  page.set_plan_cai(plan);
  ui.frames(2);
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  ui.frames(3);
  REQUIRE(world.map_fits >= 1);
  CHECK(world.map_fit.size() == page.route_cai().points.size());   // the route, not the plane
  snapshot_cai("flight_plan_18_cards_beside");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  std::filesystem::remove_all(world.folder, error);
}

// 108 fix8: the small window: the toolbar on one line (the File menu holds Load, Save and X-Plane
// FMS); the map beside the plan keeps a usable height; a window resize fits the map again
TEST_CASE("ui: the Flight plan page: the small window's toolbar and map (108 fix8)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_small";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  ImVec2 window(820.0f, 500.0f);
  mx::test::ui_harness_cai ui(
      [&page, &window] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(window);
        ImGui::Begin("##plan_small", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from  = { "XAAA", "28L" };
  plan.to    = { "XBBB", "21" };
  plan.route = "FIXAA VORC";
  page.set_plan_cai(plan);
  ui.frames(4);
  CHECK(world.map_h >= ImGui::GetFontSize() * 13.5f);   // k_beside_map_min_em, or more
  snapshot_cai("flight_plan_19_small_window");

  // the window gets smaller: the map is fitted again
  const int fits = world.map_fits;
  window         = ImVec2(600.0f, 400.0f);
  ui.frames(3);
  CHECK(world.map_fits > fits);
  CHECK(world.map_h >= ImGui::GetFontSize() * 13.5f);   // the page scrolls; the map stays usable
  window = ImVec2(820.0f, 500.0f);
  ui.frames(3);
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  std::filesystem::remove_all(world.folder, error);
}

// 108 fix10: the From / To / Alternate cards in every theme (snapshots to judge the shades)
TEST_CASE("ui: the Flight plan page: the end cards in each theme (108 fix10)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_themes";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_themes", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 260.0f));
  fp::flight_plan plan;
  plan.from = { "XAAA", "28L" };
  plan.to   = { "XBBB", "21" };
  page.set_plan_cai(plan);
  for (const char* key : { "slate", "banana", "teal_sand", "night", "high_contrast" })
  {
    REQUIRE(mx::ui::theme::set_theme_cai(key));
    ui.frames(3);
    snapshot_cai((std::string("flight_plan_20_cards_") + key).c_str());
  }
  mx::ui::theme::set_theme_cai(mx::ui::theme::k_default_theme);   // the other tests use the default
  CHECK(ui.id_conflicts() == 0);
  std::filesystem::remove_all(world.folder, error);
}

// build 109: the Advanced settings window: its three tabs, kept in the settings, sent with Build
TEST_CASE("ui: the Flight plan page: the Advanced settings (109)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_advanced";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  page.set_open_mission_cai([](const std::filesystem::path&) {});
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_advanced", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  fp::flight_plan plan;
  plan.from        = { "XAAA", "28L" };
  plan.to          = { "XBBB", "21" };
  plan.departure_z = "2026-06-21T18:55Z";
  plan.source      = fp::k_source_simbrief;
  plan.simbrief    = { { "units", "kgs" }, { "payload", "640" }, { "block_fuel", "1200" } };   // invented
  page.set_plan_cai(plan);
  ui.frames(2);
  page.build_clicked_cai();
  REQUIRE(page.build_row_open_cai());
  CHECK(page.advanced_cai().time == fp::time_choice::xplane);   // all off by default

  fp::advanced_options options;
  options.time             = fp::time_choice::preferred;
  options.months           = (1u << 5) | (1u << 6);
  options.parts            = fp::day_part_bit_cai(fp::day_part::evening);
  options.weight_on        = true;
  options.crew             = 2;
  options.simbrief_payload = true;
  options.simbrief_fuel    = true;
  page.set_advanced_cai(options);
  CHECK(settings.plan_advanced.find("\"months\":96") != std::string::npos);   // kept in the settings

  const char* names[] = { "time", "weight", "weather" };
  for (int tab = 0; tab < 3; ++tab)
  {
    page.open_advanced_cai(tab);
    ui.frames(3);
    snapshot_cai((std::string("flight_plan_21_advanced_") + names[tab]).c_str());
    ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
    CHECK(ui.id_conflicts() == 0);
  }
  // every time choice draws (its own controls)
  for (int choice = 0; choice <= 5; ++choice)
  {
    options.time = static_cast<fp::time_choice>(choice);
    page.set_advanced_cai(options);
    page.open_advanced_cai(0);
    ui.frames(2);
    CHECK(ui.id_conflicts() == 0);
  }
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);   // closes the window
  ui.frames(1);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
  ui.frames(1);

  // Build sends the options; a new page reads them back from the settings
  REQUIRE(page.build_mission_cai());
  REQUIRE(world.build_asked.has_value());
  CHECK(world.build_asked->advanced.weight_on);
  CHECK(world.build_asked->advanced.crew == 2);
  CHECK(world.build_asked->advanced.time == fp::time_choice::preferred);
  mx::ui::flight_plan_page_cai again(settings, fake_services_cai(world));
  CHECK(again.advanced_cai().simbrief_fuel);
  CHECK(again.advanced_cai().parts == fp::day_part_bit_cai(fp::day_part::evening));
  std::filesystem::remove_all(world.folder, error);
}

// build 110: the shared Advanced tabs as Generate shows them (no flight plan: its departure and
// SimBrief's weights greyed out; your fuel works)
TEST_CASE("ui: the Advanced tabs without a flight plan (Generate, 110)")
{
  fp::advanced_options             options;
  mx::ui::advanced_panel_state     state;
  bool                             changed = false;
  mx::test::ui_harness_cai ui(
      [&] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##gen_adv_test", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        changed |= mx::ui::ui_advanced_tabs_cai("gen_adv", options, nullptr, state);
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  options.weight_on = true;
  options.own_fuel  = true;
  options.fuel_kg   = 300.0;
  options.time      = fp::time_choice::preferred;   // 111: the parts of the day as toggles
  options.parts     = static_cast<std::uint8_t>(fp::day_part_bit_cai(fp::day_part::morning) | fp::day_part_bit_cai(fp::day_part::night));
  options.weather   = mx::weather::weather_choice::predefined;   // 114
  options.weather_sets = 0x05;
  const char* names[] = { "time", "weight", "weather" };
  for (int tab = 0; tab < 3; ++tab)
  {
    state.tab_pick = tab;
    ui.frames(3);
    snapshot_cai((std::string("generate_22_advanced_") + names[tab]).c_str());
    ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
    CHECK(ui.id_conflicts() == 0);
  }
  // the weights use no SimBrief plan; the choices stay as set
  state.tab_pick = 0;
  ui.frames(2);
  CHECK(options.time == fp::time_choice::preferred);
  CHECK(options.parts == 0x09);
  fp::flight_plan none;
  CHECK(fp::start_fuel_kg_cai(options, none).value_or(0.0) == doctest::Approx(300.0));
  CHECK(fp::start_payload_kg_cai(options, none).value_or(0.0) == doctest::Approx(85.0));
}

// 111 fix1: the Advanced settings fit the smallest plugin window with nothing to scroll: every tab,
// every time choice, at 820 x 500 and smaller
TEST_CASE("ui: the Advanced settings fit the small window (111 fix1)")
{
  for (const ImVec2 size : { ImVec2(820.0f, 500.0f), ImVec2(700.0f, 440.0f) })
  {
    fake_world world;
    world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_adv_fit";
    std::error_code error;
    std::filesystem::remove_all(world.folder, error);
    std::filesystem::create_directories(world.folder);
    mx::settings::settings_data settings;
    mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
    mx::test::ui_harness_cai ui(
        [&page] {
          const ImGuiViewport* view = ImGui::GetMainViewport();
          ImGui::SetNextWindowPos(view->WorkPos);
          ImGui::SetNextWindowSize(view->WorkSize);
          ImGui::Begin("##plan_adv_fit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
          page.ui_draw_cai();
          ImGui::End();
        },
        size);
    fp::flight_plan plan;
    plan.from        = { "XAAA", "28L" };
    plan.to          = { "XBBB", "21" };
    plan.departure_z = "2026-06-21T18:55Z";
    plan.simbrief    = { { "units", "kgs" }, { "payload", "640" }, { "block_fuel", "1200" } };   // invented
    page.set_plan_cai(plan);
    ui.frames(2);
    page.build_clicked_cai();
    fp::advanced_options options;
    options.weight_on   = true;
    options.own_payload = true;
    options.own_fuel    = true;
    options.weather     = mx::weather::weather_choice::predefined;   // 114
    for (int choice = 0; choice <= 5; ++choice)
      for (int tab = 0; tab < 3; ++tab)
      {
        options.time = static_cast<fp::time_choice>(choice);
        page.set_advanced_cai(options);
        page.open_advanced_cai(tab);
        ui.frames(3);
        const ImGuiWindow* window = ImGui::FindWindowByName("Advanced settings##plan_adv");
        REQUIRE(window != nullptr);
        INFO("size " << size.x << " x " << size.y << ", time choice " << choice << ", tab " << tab);
        CHECK(window->ScrollMax.y <= 0.5f);   // nothing to scroll
        CHECK(window->Pos.y >= 0.0f);
        CHECK(window->Pos.y + window->Size.y <= size.y + 0.5f);
        CHECK(ui.id_conflicts() == 0);
        if (size.y < 450.0f && tab == 0 && choice == 5)
          snapshot_cai("flight_plan_23_advanced_small");
        if (size.y < 450.0f && tab == 2 && choice == 5)
          snapshot_cai("flight_plan_23_advanced_weather_small");   // 114
        if (size.y < 450.0f && tab == 0 && choice == 1)
          snapshot_cai("flight_plan_23_advanced_departure_small");   // 114 fix1
      }
    std::filesystem::remove_all(world.folder, error);
  }

  // Generate's step 3: the body the smallest window leaves it (about 300 px): no scrolling
  fp::advanced_options         options;
  mx::ui::advanced_panel_state state;
  constexpr float              k_generate_body_h = 250.0f;   // 112 fix2: the real small window (the screenshot) left about this
  mx::test::ui_harness_cai ui(
      [&] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(ImVec2(640.0f, k_generate_body_h));
        ImGui::Begin("##gen_adv_fit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        mx::ui::ui_advanced_tabs_cai("gen_adv", options, nullptr, state);
        ImGui::End();
      },
      ImVec2(700.0f, 440.0f));
  options.weight_on = true;
  options.own_fuel  = true;
  options.weather   = mx::weather::weather_choice::predefined;   // 114: the tallest weather tab
  for (int choice = 0; choice <= 5; ++choice)
    for (int tab = 0; tab < 3; ++tab)
    {
      options.time   = static_cast<fp::time_choice>(choice);
      state.tab_pick = tab;
      ui.frames(3);
      const ImGuiWindow* window = ImGui::FindWindowByName("##gen_adv_fit");
      REQUIRE(window != nullptr);
      INFO("generate: time choice " << choice << ", tab " << tab);
      CHECK(window->ScrollMax.y <= 0.5f);
      if (tab == 0 && choice == 5)
        snapshot_cai("generate_23_advanced_small");
      if (tab == 2 && choice == 5)
        snapshot_cai("generate_23_advanced_weather_small");   // 114
    }
}

// 114 fix1: the tool row: what does not fit goes behind "..."; priority 0 always stays; the
// search shrinks first
#include "ui/common/tool_row.hpp"
#include "ui/common/widgets.hpp"

TEST_CASE("ui: a tool row shows every tool when they fit, hides the least needed when not (114 fix1, fix2)")
{
  using row_t = mx::ui::tool_row_cai;
  row_t row;
  float row_width   = 900.0f;
  int   must_drawn  = 0;
  bool  last_narrow = false;
  float right_edge  = 0.0f;   // the row's last item, this frame
  float left_edge   = 0.0f;
  std::vector<std::pair<float, float>> declared_vs_drawn;
  mx::test::ui_harness_cai ui(
      [&] {
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(row_width, 120.0f));
        ImGui::Begin("##tool_row", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        left_edge = ImGui::GetCursorScreenPos().x;
        row.clear_cai();
        declared_vs_drawn.clear();
        row.add_cai({ "search", 0, "Find", [] { return row_t::text_button_width_cai("ICAO/name wide box"); },
                      [&](bool) {
                        last_narrow = row.narrow_cai("search");
                        ImGui::Button(last_narrow ? "ICAO" : "ICAO/name wide box");
                      },
                      false, row_t::text_button_width_cai("ICAO/name wide box") - row_t::text_button_width_cai("ICAO") });
        row.add_cai({ "must", 0, "Zoom in", [] { return row_t::text_button_width_cai("Zoom in"); }, [&](bool) { ++must_drawn; ImGui::Button("Zoom in"); }, true });
        for (int each = 0; each < 8; ++each)
        {
          const std::string text = fmt::format("Tool {}", each);
          row.add_cai({ fmt::format("tool{}", each), 1 + each % 3, text, [text] { return row_t::text_button_width_cai(text.c_str()); },
                        [&, text](bool in_menu) {
                          if (in_menu)
                            row_t::menu_item_cai("*", text);
                          else
                          {
                            ImGui::Button(text.c_str());
                            declared_vs_drawn.emplace_back(row_t::text_button_width_cai(text.c_str()), ImGui::GetItemRectSize().x);
                          }
                        },
                        each == 4 });
        }
        row.add_cai({ "icon", 2, "An icon", [] { return row_t::icon_button_width_cai("X"); },
                      [&](bool in_menu) {
                        if (in_menu)
                          row_t::menu_item_cai("X", "An icon");
                        else
                        {
                          mx::ui::ui_icon_button_cai("##icon", "X");
                          declared_vs_drawn.emplace_back(row_t::icon_button_width_cai("X"), ImGui::GetItemRectSize().x);
                        }
                      } });
        row.draw_cai();
        right_edge = ImGui::GetItemRectMax().x;
        ImGui::End();
      },
      ImVec2(1000.0f, 300.0f));
  ui.frames(2);
  // wide: everything in the row, nothing behind "..." (the first frame already: no guessing)
  CHECK_FALSE(last_narrow);
  CHECK(row.hidden_count_cai() == 0);
  for (const auto& [declared, drawn] : declared_vs_drawn)
    CHECK(declared == doctest::Approx(drawn).epsilon(0.01));   // the declared widths are the drawn ones
  // just wide enough for all: still nothing hidden
  row_width = row.needed_width_cai() + ImGui::GetStyle().WindowPadding.x * 2.0f + 2.0f;
  ui.frames(2);
  CHECK(row.hidden_count_cai() == 0);
  CHECK(right_edge <= left_edge + row.needed_width_cai() + 1.0f);
  // narrow: the search gives up its room first, then tools go behind "..."; nothing is cut off
  row_width = 300.0f;
  ui.frames(2);
  CHECK(last_narrow);
  CHECK(row.hidden_count_cai() > 0);
  CHECK(right_edge <= left_edge + 300.0f - ImGui::GetStyle().WindowPadding.x * 2.0f + 1.0f);
  must_drawn = 0;
  ui.frames(1);
  CHECK(must_drawn == 1);   // priority 0 is always in the row
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(300.0f, 40.0f), 8.0f);
  CHECK(ui.id_conflicts() == 0);
  snapshot_cai("tool_row_narrow");
  // the "..." menu: a line per hidden tool, with its name
  ui.click(ImVec2(right_edge - 6.0f, 18.0f));
  ui.frames(2);
  snapshot_cai("tool_row_menu");
  // wide again: all back
  row_width = 900.0f;
  ui.frames(2);
  CHECK(row.hidden_count_cai() == 0);
}

// 116: "IFR" is a menu (Low / High); the options are cards like VFR's; the cruise level from the
// plane type when the plan has none; the level kept within the chosen airways
TEST_CASE("ui: the Flight plan page: IFR options (116)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_ifr";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  mx::settings::settings_data settings;
  settings.plan_map_mode = mx::settings::k_plan_map_beside;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  static constexpr float       k_small_width  = 820.0f;
  static constexpr float       k_small_height = 500.0f;
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_ifr", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(k_small_width, k_small_height));
  fp::flight_plan plan;
  plan.from = { "XAAA", "10L" };
  plan.to   = { "XBBB", "28R" };
  page.set_plan_cai(plan);
  ui.frames(2);
  // a prop, no cruise in the plan: Low IFR; XAAA to XBBB is southbound (west of 180: even): 8 000 ft;
  // the pilot's runways go to the finder (its SIDs / STARs)
  REQUIRE(page.start_ifr_cai(fp::ifr_level::low));
  REQUIRE(world.ifr_asked);
  CHECK(world.ifr_asked->cruise_fl == 80);
  CHECK(world.ifr_asked->level == fp::ifr_level::low);
  CHECK(world.ifr_runways == "10L/28R");
  for (int i = 0; i < 500 && page.ifr_busy_cai(); ++i)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    ui.frames(1);
  }
  REQUIRE_FALSE(page.ifr_busy_cai());
  REQUIRE(page.ifr_options_cai().size() == 2);
  CHECK(page.plan_cai().route == "FIXAA Q1 FIXBB");
  CHECK(page.plan_cai().kind == std::string(fp::k_kind_ifr));
  CHECK(page.plan_cai().cruise_ft == 8000);   // the level it searched at (the plan had none)
  ui.frames(2);
  snapshot_cai("flight_plan_26_ifr_small");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  page.choose_ifr_cai(1);
  CHECK(page.plan_cai().route == "FIXAA DCT VORC");
  // High IFR with the plan's 8 000 ft: searched at FL180 (the high airways' floor); the plan keeps 8 000
  REQUIRE(page.start_ifr_cai(fp::ifr_level::high));
  CHECK(world.ifr_asked->cruise_fl == 180);
  page.cancel_ifr_cai();
  CHECK(page.plan_cai().cruise_ft == 8000);
  // a jet, no cruise, 120 nm: the length allows 19 000; westbound even: FL180
  auto jet_plan      = plan;
  jet_plan.cruise_ft = 0;
  page.set_plan_cai(jet_plan);
  world.jet = true;
  REQUIRE(page.start_ifr_cai(fp::ifr_level::high));
  CHECK(world.ifr_asked->cruise_fl == 180);
  page.cancel_ifr_cai();
  // high terrain (a grid MORA of 21 400 ft): FL220 (even, above it)
  world.mora_ft = 21400;
  REQUIRE(page.start_ifr_cai(fp::ifr_level::high));
  CHECK(world.ifr_asked->cruise_fl == 220);
  page.cancel_ifr_cai();
  world.mora_ft.reset();
  // 116 fix1: the route's SID does not serve the pilot's runway: a hint, the route stays
  auto sid_plan        = plan;
  sid_plan.route       = "ALPHA1 FIXAA";
  sid_plan.from.runway = "28R";
  page.set_plan_cai(sid_plan);
  CHECK(page.procedure_runway_hint_cai(true).find("ALPHA1 does not serve runway 28R") != std::string::npos);
  sid_plan.from.runway = "10L";
  page.set_plan_cai(sid_plan);
  CHECK(page.procedure_runway_hint_cai(true).empty());
  // Auto runway: the wind's one goes to the finder (not "any")
  auto auto_plan        = plan;
  auto_plan.from.runway = "";
  page.set_plan_cai(auto_plan);
  REQUIRE(page.start_ifr_cai(fp::ifr_level::high));
  CHECK_FALSE(world.ifr_runways.empty());
  CHECK(world.ifr_runways.front() != '/');
  page.cancel_ifr_cai();
  CHECK_FALSE(page.ifr_busy_cai());
  std::filesystem::remove_all(world.folder, error);
}

// 116 fix4: an empty Departure is filled from the plane's airport (on the ground); a typed one stays
TEST_CASE("ui: the Flight plan page: the departure where the plane is (116 fix4)")
{
  fake_world world;
  world.folder = std::filesystem::temp_directory_path() / "mx_test_ui_flight_plan_here";
  std::error_code error;
  std::filesystem::remove_all(world.folder, error);
  std::filesystem::create_directories(world.folder);
  world.here = mx::ui::flight_plan_services::plane_airport{ "XAAA", true };
  mx::settings::settings_data settings;
  mx::ui::flight_plan_page_cai page(settings, fake_services_cai(world));
  mx::test::ui_harness_cai ui(
      [&page] {
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##plan_here", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        page.ui_draw_cai();
        ImGui::End();
      },
      ImVec2(820.0f, 500.0f));
  ui.frames(2);
  CHECK(page.plan_cai().from.icao == "XAAA");   // filled once
  // a plan with its own departure: it stays
  fp::flight_plan typed;
  typed.from = { "XBBB", "" };
  page.set_plan_cai(typed);
  world.now += 5.0;
  ui.frames(2);
  CHECK(page.plan_cai().from.icao == "XBBB");
  // in the air over the airport: a new plan is not filled (only on the ground)
  world.here->on_ground = false;
  page.new_plan_cai();
  world.now += 5.0;
  ui.frames(2);
  CHECK(page.plan_cai().from.icao.empty());
  // back on the ground: filled
  world.here->on_ground = true;
  world.now += 5.0;
  ui.frames(2);
  CHECK(page.plan_cai().from.icao == "XAAA");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(820.0f, 500.0f), 12.0f);
  CHECK(ui.id_conflicts() == 0);
  snapshot_cai("flight_plan_27_here_small");
  std::filesystem::remove_all(world.folder, error);
}
