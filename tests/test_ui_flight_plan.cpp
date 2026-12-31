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

#include "core/settings/settings.hpp"
#include "ui/user/flight_plan_page.hpp"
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
  std::string           simbrief_asked_id;      // 107
  std::optional<fp::plan_mission_request> build_asked;   // 108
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
      return fp::procedure_info{ "ALPHA1", { "FIXAA" } };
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
  ui.frames(2);
  CHECK(world.map_points > page.route_cai().points.size());   // the other option's faint line
  snapshot_cai("flight_plan_12_vfr");
  ui.sweep(ImVec2(0.0f, 0.0f), ImVec2(k_small_width, k_small_height), 12.0f);
  CHECK(ui.id_conflicts() == 0);

  page.choose_vfr_cai(1);
  ui.frames(2);
  CHECK(page.plan_cai().route == "XDDD");
  CHECK(page.plan_cai().cruise_ft == 4500);   // a cruise altitude that is set stays
  CHECK(page.suggested_cruise_ft_cai() == 6500);   // XDDD at 2 000 ft: 5 000 needed, even + 500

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
