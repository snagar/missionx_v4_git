// =====================================================================================
// tests/test_ui_plate.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 63 fix3: the plate's cards on the map, driven with the mouse (ImGui without a
//   window, tests/ui_harness.hpp). The map, the procedure layer and an "airport card" are
//   drawn as in the map panel. Checked:
//     - fix6: the cards are pinned to the map (lat / lon): a pan moves them with the box;
//     - a zoom moves the cards with the box; zooming back returns them;
//     - a click on a fix opens its note: the map and the cards stay, no fit;
//     - a click on a line of the open plate's procedure switches its route: no fit;
//     - a card dragged and released moves by the drag; a later pan moves it with the map;
//       a double-click on it puts it back (where it first appeared on the map);
//     - build 64: the wheel over a card zooms the map; Ctrl+wheel there does not zoom;
//     - build 65: the detail tags (limits, refs, courses) show / hide; zoomed out they hide;
//     - build 66: the MSA circle (tag, size), the briefing lines;
//     - build 68: fix roles show / hide;
//     - the airport card is on top: a plate card may go under it, and the mouse there
//       belongs to the airport card.
//   The navigation data is made up (tests/nav_test_data.hpp, airport "XQTS").
// =====================================================================================

#include <optional>
#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "core/map/world_data.hpp"
#include "core/nav/cifp_reader.hpp"
#include "core/nav/nav_index.hpp"
#include "core/nav/procedures.hpp"
#include "nav_test_data.hpp"
#include "ui/common/navaid_layer.hpp"
#include "core/settings/settings.hpp"
#include "core/util/status_board.hpp"
#include "ui/common/procedure_layer.hpp"
#include "ui/common/weather_layer.hpp"
#include "ui/common/widgets.hpp"
#include "ui/common/world_map_view.hpp"
#include "ui_harness.hpp"

using namespace mx::nav;
using mx::test::ui_harness_cai;

namespace
{

constexpr float k_test_airport_w  = 340.0f;   // the airport card's width
constexpr float k_test_start_ppd  = 300.0f;   // the map's zoom before the plate's fit
constexpr float k_test_tol_px     = 1.0f;     // "did not move"
constexpr float k_test_free_px    = 24.0f;    // a free point is this far from cards and fixes

struct plate_scene
{
  mx::map::world_data_loader_cai           loader;   // never started: an empty map (no world file)
  mx::ui::world_map_view_cai               view{ loader };
  mx::ui::procedure_layer_cai              procs;
  std::shared_ptr<const airport_procedures> ap;
  bool                                     airport_card{ false };
  bool                                     airport_hovered{ false };
  bool                                     airport_bg_own{ false };   // build 67 fix1
  std::unique_ptr<ui_harness_cai>          ui;

  explicit plate_scene(bool with_airport_card = false, ImVec2 display = ImVec2(mx::test::k_harness_width, mx::test::k_harness_height)) : airport_card(with_airport_card)
  {
    nav_index_cai index;
    index.load_text_cai(mx::test_data::k_fix, mx::test_data::k_nav, mx::test_data::k_msa);
    nav_source_info src;
    src.available = true;
    ap = std::make_shared<const airport_procedures>(assemble_procedures_cai(index, read_cifp_text_cai("XQTS", mx::test_data::k_cifp), src, 10.0, 20.0));
    view.draw_layers = [this](ImDrawList* dl, bool hovered) { procs.draw_cai(view, dl, hovered); };
    view.on_click    = [this](double, double) { procs.click_cai(view, ImGui::GetIO().MousePos); };
    mx::ui::map_view_state st;
    st.center_lat = 10.0;
    st.center_lon = 20.0;
    st.ppd        = k_test_start_ppd;
    view.set_state_cai(st);
    ui = std::make_unique<ui_harness_cai>([this] { body_cai(); }, display);
    ui->frames(2);
  }

  // the map panel, in short: the map, the plate, the airport card on top
  void body_cai()
  {
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Map", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
                   | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    view.set_insets_cai(0.0f, airport_card ? k_test_airport_w + 12.0f : 0.0f);
    view.ui_draw_cai("test_map");
    procs.ui_plate_cai(view);
    view.ui_status_bar_cai("test");   // build 71: as the map panel: after the cards, before the airport card
    airport_hovered = false;
    if (airport_card)
    {
      const ImVec2 o  = view.origin_cai();
      const ImVec2 sz = view.size_cai();
      // build 67 fix1: as the map panel: a floating child (its background on its own layer)
      if (mx::ui::ui_begin_floating_child_cai("##airport", ImVec2(o.x + sz.x - k_test_airport_w - 6.0f, o.y + 6.0f),
                                              ImVec2(k_test_airport_w, sz.y - 12.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoMove))
      {
        // its background was drawn in its own draw list (not on the map, under the plate cards)
        airport_bg_own = ImGui::GetWindowDrawList()->IdxBuffer.Size > 0;   // its border, before any content
        ImGui::TextUnformatted("XQTS  Test airport");
      }
      ImGui::EndChild();
      airport_hovered = ImGui::IsItemHovered();
      view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    ImGui::End();
  }

  void open_cai(proc_kind kind, const char* ident)
  {
    const procedure* p = ap->cifp.find_cai(kind, ident);
    REQUIRE(p != nullptr);
    procs.show_cai(ap, *p);
    procs.open_plate_cai(ap->icao, kind, ident, {}, {}, true);
    ui->frames(4);   // the fit (two frames), then the cards are pinned
  }

  [[nodiscard]] std::vector<ImVec4> cards_cai() const
  {
    std::vector<ImVec4> out;
    for (int id = 1; id <= 3; ++id)
      if (const auto r = procs.card_rect_cai(id))
        out.push_back(*r);
    return out;
  }
  [[nodiscard]] static bool inside_cai(const ImVec4& r, ImVec2 p, float pad)
  {
    return p.x >= r.x - pad && p.x <= r.z + pad && p.y >= r.y - pad && p.y <= r.w + pad;
  }
  [[nodiscard]] bool on_card_cai(ImVec2 p, float pad) const
  {
    for (const auto& r : cards_cai())
      if (inside_cai(r, p, pad))
        return true;
    if (airport_card)
    {
      const ImVec2 o  = view.origin_cai();
      const ImVec2 sz = view.size_cai();
      if (p.x >= o.x + sz.x - k_test_airport_w - 6.0f - pad)
        return true;
    }
    return false;
  }
  // the procedure's fixes and navaids on screen (not the runway)
  [[nodiscard]] std::vector<std::pair<std::string, ImVec2>> fixes_cai(proc_kind kind, const char* ident) const
  {
    std::vector<std::pair<std::string, ImVec2>> out;
    const procedure* p = ap->cifp.find_cai(kind, ident);
    if (p == nullptr)
      return out;
    for (const auto& t : p->transitions)
      for (const auto& l : t.legs)
        if (!l.fix.empty() && !(l.fix.section == 'P' && l.fix.subsection == 'G'))
          if (const auto* f = ap->fix_cai(l.fix); f != nullptr && f->found)
            out.emplace_back(f->ident, view.to_screen_cai(f->lat, f->lon));
    for (const auto* n : ap->navaids_of_cai(*p))
      out.emplace_back(n->ident, view.to_screen_cai(n->lat, n->lon));
    return out;
  }
  [[nodiscard]] bool in_map_cai(ImVec2 p, float pad) const
  {
    const ImVec2 o  = view.origin_cai();
    const ImVec2 sz = view.size_cai();
    return p.x >= o.x + pad && p.y >= o.y + pad && p.x <= o.x + sz.x - pad && p.y <= o.y + sz.y - pad;
  }
  [[nodiscard]] bool near_fix_cai(ImVec2 p, proc_kind kind, const char* ident, float d) const
  {
    for (const auto& [name, q] : fixes_cai(kind, ident))
      if (std::hypot(q.x - p.x, q.y - p.y) < d)
        return true;
    return false;
  }
  // an empty map point: no card, no fix, room around it
  [[nodiscard]] ImVec2 free_point_cai(proc_kind kind, const char* ident) const
  {
    const ImVec2 o  = view.origin_cai();
    const ImVec2 sz = view.size_cai();
    for (float y = o.y + 60.0f; y < o.y + sz.y - 60.0f; y += 20.0f)
      for (float x = o.x + 60.0f; x < o.x + sz.x - 60.0f; x += 20.0f)
      {
        const ImVec2 p(x, y);
        if (!on_card_cai(p, k_test_free_px) && !near_fix_cai(p, kind, ident, k_test_free_px * 2.0f))
          return p;
      }
    FAIL("no free point on the map");
    return o;
  }
  // a point inside the first card (where it is now)
  [[nodiscard]] ImVec2 mouse_over_card_cai() const
  {
    const auto c = cards_cai();
    REQUIRE(!c.empty());
    return ImVec2((c[0].x + c[0].z) * 0.5f, c[0].w - 3.0f);
  }
  [[nodiscard]] ImVec2 airport_screen_cai() const { return view.to_screen_cai(10.0, 20.0); }
};

bool same_rect_cai(const ImVec4& a, const ImVec4& b, float tol = k_test_tol_px)
{
  return std::abs(a.x - b.x) <= tol && std::abs(a.y - b.y) <= tol && std::abs(a.z - b.z) <= tol && std::abs(a.w - b.w) <= tol;
}

void check_same_cards_cai(const std::vector<ImVec4>& before, const std::vector<ImVec4>& after)
{
  REQUIRE(before.size() == after.size());
  for (std::size_t i = 0; i < before.size(); ++i)
  {
    INFO("card " << i << " before " << before[i].x << "," << before[i].y << " after " << after[i].x << "," << after[i].y);
    CHECK(same_rect_cai(before[i], after[i]));
  }
}

void check_cards_moved_cai(const std::vector<ImVec4>& before, const std::vector<ImVec4>& after, ImVec2 d)
{
  REQUIRE(before.size() == after.size());
  for (std::size_t i = 0; i < before.size(); ++i)
  {
    INFO("card " << i << " before " << before[i].x << "," << before[i].y << " after " << after[i].x << "," << after[i].y);
    CHECK(same_rect_cai(ImVec4(before[i].x + d.x, before[i].y + d.y, before[i].z + d.x, before[i].w + d.y), after[i], 1.5f));
  }
}

// a point inside a card with no button or text under it (its bottom padding, in the middle)
ImVec2 card_grip_cai(const ImVec4& r)
{
  return ImVec2((r.x + r.z) * 0.5f, r.w - 3.0f);
}

} // namespace

TEST_CASE("plate: a map pan moves the cards with the procedure (build 63 fix6)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  const int  fits   = sc.procs.fit_count_cai();
  const auto before = sc.cards_cai();
  REQUIRE(!before.empty());
  const ImVec2 box0 = sc.airport_screen_cai();

  const ImVec2 from = sc.free_point_cai(proc_kind::approach, "I09");
  sc.ui->drag(from, ImVec2(from.x + 150.0f, from.y + 100.0f));
  const ImVec2 box1 = sc.airport_screen_cai();
  CHECK(box1.x - box0.x == doctest::Approx(150.0).epsilon(0.03));
  CHECK(box1.y - box0.y == doctest::Approx(100.0).epsilon(0.03));
  check_cards_moved_cai(before, sc.cards_cai(), ImVec2(box1.x - box0.x, box1.y - box0.y));
  CHECK(sc.procs.fit_count_cai() == fits);
  CHECK(!sc.procs.dragging_card_cai());

  // and back the other way, a few frames later
  sc.ui->frames(5);
  const ImVec2 from2 = sc.free_point_cai(proc_kind::approach, "I09");
  sc.ui->drag(from2, ImVec2(from2.x - 220.0f, from2.y - 40.0f));
  const ImVec2 box2 = sc.airport_screen_cai();
  check_cards_moved_cai(before, sc.cards_cai(), ImVec2(box2.x - box0.x, box2.y - box0.y));
  CHECK(sc.procs.fit_count_cai() == fits);
}

TEST_CASE("plate: a zoom moves the cards with the box; zooming back returns them (build 63 fix5)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  const auto before = sc.cards_cai();
  REQUIRE(!before.empty());
  const ImVec2 g0   = sc.airport_screen_cai();
  const float  ppd0 = sc.view.state_cai().ppd;
  const ImVec2 at   = sc.on_card_cai(g0, 4.0f) ? sc.free_point_cai(proc_kind::approach, "I09") : g0;
  sc.ui->wheel(at, -3);
  const auto   after = sc.cards_cai();
  const ImVec2 g1    = sc.airport_screen_cai();
  const float  r     = sc.view.state_cai().ppd / ppd0;
  REQUIRE(r < 0.9f);
  REQUIRE(after.size() == before.size());
  for (std::size_t i = 0; i < before.size(); ++i)
  {
    INFO("card " << i);
    // its corner keeps its place relative to the box, scaled like the map
    CHECK(after[i].x - g1.x == doctest::Approx((before[i].x - g0.x) * r).epsilon(0.02));
    CHECK(after[i].y - g1.y == doctest::Approx((before[i].y - g0.y) * r).epsilon(0.02));
    CHECK(after[i].z - after[i].x < before[i].z - before[i].x);   // smaller
  }
  sc.ui->wheel(at, 3);
  CHECK(sc.view.state_cai().ppd == doctest::Approx(ppd0).epsilon(0.001));
  check_same_cards_cai(before, sc.cards_cai());
}

TEST_CASE("plate: a click on a fix shows its note, nothing moves (build 63 fix3)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  const int    fits   = sc.procs.fit_count_cai();
  const auto   before = sc.cards_cai();
  const auto   state  = sc.view.state_cai();
  // a fix on screen, not under a card, apart from the other fixes
  std::string  ident;
  ImVec2       at;
  const auto   fixes = sc.fixes_cai(proc_kind::approach, "I09");
  for (const auto& [name, q] : fixes)
  {
    if (!sc.in_map_cai(q, 30.0f) || sc.on_card_cai(q, 12.0f))
      continue;
    bool alone = true;
    for (const auto& [n2, q2] : fixes)
      if (n2 != name && std::hypot(q2.x - q.x, q2.y - q.y) < 2.0f * mx::ui::k_proc_fix_hit_px)
        alone = false;
    if (alone)
    {
      ident = name;
      at    = q;
      break;
    }
  }
  REQUIRE(!ident.empty());
  sc.ui->click(ImVec2(at.x + 2.0f, at.y + 1.0f));
  REQUIRE(sc.procs.fix_note_cai().has_value());
  CHECK(sc.procs.fix_note_cai()->f.ident == ident);
  CHECK(sc.procs.fit_count_cai() == fits);
  CHECK(sc.view.state_cai().center_lat == doctest::Approx(state.center_lat));
  CHECK(sc.view.state_cai().center_lon == doctest::Approx(state.center_lon));
  CHECK(sc.view.state_cai().ppd == doctest::Approx(state.ppd));
  check_same_cards_cai(before, sc.cards_cai());

  // a click on empty map closes it
  sc.ui->click(sc.free_point_cai(proc_kind::approach, "I09"));
  CHECK(!sc.procs.fix_note_cai().has_value());
  CHECK(sc.procs.fit_count_cai() == fits);
}

TEST_CASE("plate: a click on a line of the open plate switches its route, nothing moves (build 63 fix3)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  CHECK(sc.procs.plate_route_cai() == "|");
  const int  fits   = sc.procs.fit_count_cai();
  const auto before = sc.cards_cai();
  const auto state  = sc.view.state_cai();
  // a point on the "TSV" approach transition, away from the fixes and the cards
  std::optional<ImVec2> at;
  REQUIRE(sc.procs.shown_cai().size() == 1);
  for (const auto& path : sc.procs.shown_cai()[0].paths)
    for (const auto& seg : path.segments)
    {
      if (at || seg.transition == nullptr || seg.transition->route_type != 'A' || seg.points.size() < 2)
        continue;
      for (std::size_t k = 1; k < seg.points.size() && !at; ++k)
        for (float t = 0.2f; t <= 0.8f && !at; t += 0.1f)
        {
          const ImVec2 a = sc.view.to_screen_cai(seg.points[k - 1].lat, seg.points[k - 1].lon);
          const ImVec2 b = sc.view.to_screen_cai(seg.points[k].lat, seg.points[k].lon);
          const ImVec2 p(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
          if (sc.in_map_cai(p, 30.0f) && !sc.on_card_cai(p, 12.0f) && !sc.near_fix_cai(p, proc_kind::approach, "I09", 3.0f * mx::ui::k_proc_fix_hit_px))
            at = p;
        }
    }
  REQUIRE(at.has_value());
  sc.ui->click(*at);
  CHECK(sc.procs.plate_route_cai() == "|TSV");
  CHECK(sc.procs.fit_count_cai() == fits);
  CHECK(sc.view.state_cai().ppd == doctest::Approx(state.ppd));
  CHECK(sc.view.state_cai().center_lat == doctest::Approx(state.center_lat));
  check_same_cards_cai(before, sc.cards_cai());
}

TEST_CASE("plate: a dragged card stays where it was left on the map; a double-click puts it back (build 63 fix6)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  const auto before = sc.cards_cai();
  REQUIRE(!before.empty());
  const ImVec4 r0 = before[0];
  // toward the middle of the map (room to move)
  const ImVec2 o   = sc.view.origin_cai();
  const ImVec2 sz  = sc.view.size_cai();
  const float  dx  = (r0.x + r0.z) * 0.5f < o.x + sz.x * 0.5f ? 60.0f : -60.0f;
  const float  dy  = (r0.y + r0.w) * 0.5f < o.y + sz.y * 0.5f ? 40.0f : -40.0f;
  const ImVec2 grip = card_grip_cai(r0);
  sc.ui->press_and_move(grip, ImVec2(grip.x + dx, grip.y + dy));
  CHECK(sc.procs.dragging_card_cai());
  sc.ui->release();
  CHECK(!sc.procs.dragging_card_cai());
  const auto moved = sc.cards_cai();
  REQUIRE(!moved.empty());
  const ImVec4 r1 = moved[0];
  CHECK(r1.x - r0.x == doctest::Approx(dx).epsilon(0.03));
  CHECK(r1.y - r0.y == doctest::Approx(dy).epsilon(0.03));

  // a map pan now: the card moves with the map
  const ImVec2 box0 = sc.airport_screen_cai();
  const ImVec2 from = sc.free_point_cai(proc_kind::approach, "I09");
  sc.ui->drag(from, ImVec2(from.x + 120.0f, from.y + 80.0f));
  const ImVec2 box1 = sc.airport_screen_cai();
  const ImVec2 d(box1.x - box0.x, box1.y - box0.y);
  CHECK(d.x > 100.0f);
  const ImVec4 r2 = sc.cards_cai()[0];
  CHECK(same_rect_cai(r2, ImVec4(r1.x + d.x, r1.y + d.y, r1.z + d.x, r1.w + d.y), 1.5f));

  // a double-click on it: back where it first appeared (on the map, so moved by the pan)
  sc.ui->double_click(card_grip_cai(r2));
  CHECK(same_rect_cai(sc.cards_cai()[0], ImVec4(r0.x + d.x, r0.y + d.y, r0.z + d.x, r0.w + d.y), 1.5f));
}

TEST_CASE("plate: the airport card is on top; a plate card may go under it (build 63 fix3, 67)")
{
  plate_scene sc(true);
  sc.open_cai(proc_kind::approach, "I09");
  const ImVec2 o            = sc.view.origin_cai();
  const ImVec2 sz           = sc.view.size_cai();
  const float  airport_left = o.x + sz.x - k_test_airport_w - 6.0f;
  const auto   before       = sc.cards_cai();
  REQUIRE(!before.empty());
  for (const auto& r : before)
    CHECK(r.x < airport_left);   // first placed in the visible part

  // drag the first card right: its left edge 20 px under the airport card
  const ImVec4 r0   = before[0];
  const ImVec2 grip = card_grip_cai(r0);
  sc.ui->drag(grip, ImVec2(grip.x + (airport_left + 20.0f - r0.x), grip.y));
  const ImVec4 r1 = sc.cards_cai()[0];
  CHECK(r1.x == doctest::Approx(airport_left + 20.0f).epsilon(0.01));

  // the mouse over both: it belongs to the airport card (no card drag starts there)
  const ImVec2 both((r1.x + std::min(r1.z, o.x + sz.x - 10.0f)) * 0.5f, (r1.y + r1.w) * 0.5f);
  sc.ui->move(both);
  sc.ui->frames(1);
  CHECK(sc.airport_hovered);
  sc.ui->press_and_move(both, ImVec2(both.x - 50.0f, both.y));
  CHECK(!sc.procs.dragging_card_cai());
  sc.ui->release();
  CHECK(same_rect_cai(sc.cards_cai()[0], r1));

  // build 67: drawn in the map's stack order: every plate card before (under) the airport card
  const ImDrawData* dd = ImGui::GetDrawData();
  REQUIRE(dd != nullptr);
  int airport_at = -1;
  int last_plate = -1;
  for (int i = 0; i < dd->CmdListsCount; ++i)
  {
    const char* owner = dd->CmdLists[i]->_OwnerName;
    if (owner == nullptr)
      continue;
    const std::string name(owner);
    if (name.find("##airport") != std::string::npos)
      airport_at = i;
    if (name.find("##plate") != std::string::npos || name.find("##fix_note") != std::string::npos)
      last_plate = i;
  }
  REQUIRE(airport_at >= 0);
  REQUIRE(last_plate >= 0);
  CHECK(last_plate < airport_at);
  // build 67 fix1: and its background is on its own layer (ImGui would draw it on the map,
  // under the plate cards, when it does not overlap the child begun before it)
  CHECK(sc.airport_bg_own);
}

TEST_CASE("plate: the wheel over a card zooms the map; Ctrl+wheel does not (build 64)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  const auto cards = sc.cards_cai();
  REQUIRE(!cards.empty());
  const ImVec2 over = card_grip_cai(cards[0]);
  const float  ppd0 = sc.view.state_cai().ppd;
  sc.ui->wheel(over, -1);
  CHECK(sc.view.state_cai().ppd == doctest::Approx(ppd0 / mx::ui::k_map_wheel_zoom).epsilon(0.001));
  // the map point under the mouse stays put (the zoom is around it)
  const float ppd1 = sc.view.state_cai().ppd;
  sc.ui->wheel(sc.mouse_over_card_cai(), -1, true);
  CHECK(sc.view.state_cai().ppd == doctest::Approx(ppd1).epsilon(0.0001));
}

TEST_CASE("plate: the detail tags show and hide what is drawn; zoomed out they hide (build 65)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  using tag = mx::ui::procedure_layer_cai::plate_tag;
  CHECK(sc.procs.tag_on_cai(tag::limits));    // the default: limits, courses
  CHECK(!sc.procs.tag_on_cai(tag::refs));
  CHECK(sc.procs.tag_on_cai(tag::courses));
  sc.procs.set_tag_cai(tag::refs, true);
  CHECK(sc.procs.tag_on_cai(tag::refs));

  // zoomed in on the approach: all three are drawn
  mx::ui::map_view_state st;
  st.center_lat = 10.05;
  st.center_lon = 20.0;
  st.ppd        = 2000.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(3);
  const auto on = sc.procs.drawn_cai();
  CHECK(on.limits > 0);
  CHECK(on.refs > 0);   // CHARL and DELTA are defined from IXQT
  CHECK(on.courses > 0);

  // all off: none
  sc.procs.set_tag_cai(tag::limits, false);
  sc.procs.set_tag_cai(tag::refs, false);
  sc.procs.set_tag_cai(tag::courses, false);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().limits == 0);
  CHECK(sc.procs.drawn_cai().refs == 0);
  CHECK(sc.procs.drawn_cai().courses == 0);

  // on again, but zoomed far out: they hide by themselves
  sc.procs.set_tag_cai(tag::limits, true);
  sc.procs.set_tag_cai(tag::refs, true);
  sc.procs.set_tag_cai(tag::courses, true);
  st.ppd = 100.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().limits == 0);
  CHECK(sc.procs.drawn_cai().refs == 0);
  CHECK(sc.procs.drawn_cai().courses == 0);
}

TEST_CASE("plate: the MSA circle and the briefing (build 66)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  using tag = mx::ui::procedure_layer_cai::plate_tag;
  sc.procs.set_tag_cai(tag::msa, true);
  mx::ui::map_view_state st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = 300.0f;   // the 25 nm circle: 125 px
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().msa == 1);
  st.ppd = 50.0f;   // too small on screen
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().msa == 0);
  st.ppd = 300.0f;
  sc.view.set_state_cai(st);
  sc.procs.set_tag_cai(tag::msa, false);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().msa == 0);

  // the briefing: the frequencies an approach needs (not departure), the missed approach
  sc.procs.set_frequencies_cai("XQTS", { { 1050, "ATIS", 127.5, "" }, { 1056, "Departure", 124.0, "" }, { 1055, "Approach", 119.2, "" },
                                         { 1054, "Tower", 118.3, "" } });
  const procedure* i09 = sc.ap->cifp.find_cai(proc_kind::approach, "I09");
  REQUIRE(i09 != nullptr);
  const auto lines = sc.procs.briefing_lines_cai("XQTS", *i09);
  REQUIRE(lines.size() == 2);   // frequencies, missed approach (an ILS: its course is in the facts)
  CHECK(lines[0].find("ATIS 127.500") == 0);
  CHECK(lines[0].find("Approach 119.200") != std::string::npos);
  CHECK(lines[0].find("Tower 118.300") != std::string::npos);
  CHECK(lines[0].find("Departure") == std::string::npos);
  CHECK(lines[1].rfind("Missed approach: Turn right, climb on course 090", 0) == 0);
  sc.ui->frames(2);   // the card draws it (no crash)
}

TEST_CASE("plate: fix roles on the map (build 68)")
{
  plate_scene sc;
  sc.open_cai(proc_kind::approach, "I09");
  using tag = mx::ui::procedure_layer_cai::plate_tag;
  CHECK(sc.procs.tag_on_cai(tag::roles));     // on by default
  CHECK(sc.procs.tag_on_cai(tag::descent));
  mx::ui::map_view_state st;
  st.center_lat = 10.05;
  st.center_lon = 20.0;
  st.ppd        = 2000.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(3);
  CHECK(sc.procs.drawn_cai().roles > 0);   // IF CHARL, FAF DELTA
  sc.procs.set_tag_cai(tag::roles, false);
  sc.ui->frames(2);
  CHECK(sc.procs.drawn_cai().roles == 0);
}

TEST_CASE("map: the status bar's zoom level and the room it keeps (build 71)")
{
  plate_scene sc;
  mx::ui::map_view_state st;
  st.ppd = static_cast<float>(mx::ui::k_map_zoom_tile_px / 360.0 * 64.0);   // the world in 256 px x 64: zoom 6
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(sc.view.zoom_level_cai() == doctest::Approx(6.0).epsilon(0.01));
  st.ppd *= 8.0f;
  sc.view.set_state_cai(st);
  CHECK(sc.view.zoom_level_cai() == doctest::Approx(9.0).epsilon(0.01));
  CHECK(sc.view.status_bar_height_cai() > 0.0f);
  CHECK(sc.view.visible_height_cai() == doctest::Approx(sc.view.size_cai().y - sc.view.status_bar_height_cai()));
}

TEST_CASE("map: navaids by zoom, no double labels, a click shows the note (build 72)")
{
  plate_scene              sc;
  mx::ui::navaid_layer_cai navaids;
  mx::db::navaid_row       vor;
  vor.code  = 3;
  vor.ident = "ZZV";
  vor.name  = "TEST VOR";
  vor.type  = "VOR-DME";
  vor.lat   = 10.05;
  vor.lon   = 20.10;
  vor.freq  = 11330;
  mx::db::navaid_row ndb = vor;
  ndb.code  = 2;
  ndb.ident = "ZZN";
  ndb.name  = "TEST NDB";
  ndb.type  = "NDB";
  ndb.lon   = 19.90;
  ndb.freq  = 362;
  mx::db::navaid_row tsv = vor;   // a navaid that the shown approach names
  tsv.ident = "TSV";
  tsv.lat   = 10.2;
  tsv.lon   = 20.2;
  navaids.set_rows_for_test_cai({ vor, ndb, tsv });
  sc.view.draw_layers = [&](ImDrawList* dl, bool hovered) {
    navaids.draw_cai(sc.view, dl, 0, [&](const std::string& ident) { return sc.procs.names_fix_cai(ident); });
    sc.procs.draw_cai(sc.view, dl, hovered);
  };
  sc.view.on_click = [&](double, double) {
    if (const auto fix = navaids.hit_cai(sc.view, ImGui::GetIO().MousePos))
      sc.procs.show_fix_note_cai(*fix);
    else
      sc.procs.click_cai(sc.view, ImGui::GetIO().MousePos);
  };
  mx::ui::map_view_state st;
  st.center_lat = 10.05;
  st.center_lon = 20.0;
  auto lmbda_zoom = [&](float ppd) {
    st.ppd = ppd;
    sc.view.set_state_cai(st);
    sc.ui->frames(3);
  };
  lmbda_zoom(20.0f);
  CHECK(navaids.drawn_cai() == 0);   // too far out
  lmbda_zoom(60.0f);
  CHECK(navaids.drawn_cai() == 2);   // the two VORs only
  CHECK(navaids.labelled_cai() == 0);
  lmbda_zoom(300.0f);
  CHECK(navaids.drawn_cai() == 3);
  CHECK(navaids.labelled_cai() == 3);   // no procedure shown yet

  // the approach names TSV: no second label for it
  const procedure* i09 = sc.ap->cifp.find_cai(proc_kind::approach, "I09");
  REQUIRE(i09 != nullptr);
  sc.procs.show_cai(sc.ap, *i09);
  sc.ui->frames(3);
  CHECK(navaids.labelled_cai() == 2);

  // a click on the VOR: its note (no plate needed)
  sc.procs.hide_all_cai();
  sc.ui->frames(2);
  sc.ui->click(sc.view.to_screen_cai(vor.lat, vor.lon));
  REQUIRE(sc.procs.fix_note_cai().has_value());
  CHECK(sc.procs.fix_note_cai()->f.ident == "ZZV");
  CHECK(sc.procs.fix_note_cai()->from_map);
}

TEST_CASE("map: ILS / LOC course lines by zoom (build 73)")
{
  plate_scene              sc;
  mx::ui::navaid_layer_cai navaids;
  mx::db::navaid_row       ils;
  ils.code        = 4;
  ils.ident       = "IXQT";
  ils.name        = "09";
  ils.icao        = "XQTS";
  ils.lat         = 10.0;
  ils.lon         = 20.06;
  ils.freq        = 10990;
  ils.bearing_deg = 90.0;
  navaids.set_ils_rows_for_test_cai({ ils });
  int detail_shift    = 0;
  sc.view.draw_layers = [&](ImDrawList* dl, bool) { navaids.draw_ils_cai(sc.view, dl, detail_shift); };
  mx::ui::map_view_state st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = 50.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 0);   // zoomed out
  st.ppd = 400.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 1);
  detail_shift = -3;   // "show from" much later: hidden at this zoom
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 0);
}

TEST_CASE("map: weather stations by zoom and their colours (build 73)")
{
  plate_scene               sc;
  mx::ui::weather_layer_cai weather;
  mx::weather::station_metar station;
  station.icao            = "XQTS";
  station.lat             = 10.0;
  station.lon             = 20.0;
  station.flight_category = "IFR";
  station.wind_dir_deg    = 270;
  station.wind_kt         = 12;
  const std::vector<mx::weather::station_metar> stations{ station };
  sc.view.draw_layers = [&](ImDrawList* dl, bool hovered) { weather.draw_cai(sc.view, dl, hovered, stations); };
  mx::ui::map_view_state st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = 30.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(weather.drawn_cai() == 0);   // zoomed out
  st.ppd = 300.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(weather.drawn_cai() == 1);
  CHECK(mx::ui::weather_layer_cai::category_color_cai("VFR") != mx::ui::weather_layer_cai::category_color_cai("IFR"));
}

TEST_CASE("map: with a plate open, only its ILS line (build 74)")
{
  plate_scene              sc;
  mx::ui::navaid_layer_cai navaids;
  mx::db::navaid_row       own;
  own.code        = 4;
  own.ident       = "IXQT";   // the I09 approach's localizer
  own.lat         = 10.0;
  own.lon         = 20.06;
  own.freq        = 10990;
  own.bearing_deg = 90.0;
  mx::db::navaid_row other = own;
  other.ident       = "IOTH";
  other.lat         = 10.02;
  other.bearing_deg = 270.0;
  navaids.set_ils_rows_for_test_cai({ own, other });
  sc.view.draw_layers = [&](ImDrawList* dl, bool hovered) {
    using tag       = mx::ui::procedure_layer_cai::plate_tag;
    const auto only = sc.procs.tag_on_cai(tag::ils_plate) ? sc.procs.plate_localizer_cai() : std::nullopt;
    navaids.draw_ils_cai(sc.view, dl, 0, only);
    sc.procs.draw_cai(sc.view, dl, hovered);
  };
  mx::ui::map_view_state st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = 400.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 2);   // no plate: all
  sc.open_cai(proc_kind::approach, "I09");
  REQUIRE(sc.procs.plate_localizer_cai().has_value());
  CHECK(*sc.procs.plate_localizer_cai() == "IXQT");
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 1);   // only the plate's
  sc.procs.set_tag_cai(mx::ui::procedure_layer_cai::plate_tag::ils_plate, false);
  sc.ui->frames(2);
  CHECK(navaids.ils_drawn_cai() == 2);
}

TEST_CASE("map: wind barbs: feathers by speed; calm, variable, strong (build 74 fix1)")
{
  using mx::ui::weather_layer_cai;
  auto f = weather_layer_cai::feathers_cai(15);
  CHECK(f.pennants == 0);
  CHECK(f.full == 1);
  CHECK(f.half == 1);
  f = weather_layer_cai::feathers_cai(55);
  CHECK(f.pennants == 1);
  CHECK(f.full == 0);
  CHECK(f.half == 1);
  f = weather_layer_cai::feathers_cai(73);   // to 75: 50 + 2 x 10 + 5
  CHECK(f.pennants == 1);
  CHECK(f.full == 2);
  CHECK(f.half == 1);
  f = weather_layer_cai::feathers_cai(2);
  CHECK(f.pennants + f.full + f.half == 0);

  plate_scene       sc;
  weather_layer_cai weather;
  mx::weather::station_metar calm;
  calm.icao    = "CALM";
  calm.lat     = 10.0;
  calm.lon     = 19.9;
  calm.wind_kt = 0;
  mx::weather::station_metar variable = calm;
  variable.icao          = "VRBL";
  variable.lon           = 20.0;
  variable.wind_kt       = 5;
  variable.wind_variable = true;
  mx::weather::station_metar strong = calm;
  strong.icao         = "WIND";
  strong.lon          = 20.1;
  strong.wind_dir_deg = 270;
  strong.wind_kt      = 55;
  strong.gust_kt      = 70;
  const std::vector<mx::weather::station_metar> stations{ calm, variable, strong };
  sc.view.draw_layers = [&](ImDrawList* dl, bool hovered) { weather.draw_cai(sc.view, dl, hovered, stations); };
  mx::ui::map_view_state st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = 80.0f;   // dots, no barbs yet
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(weather.drawn_cai() == 3);
  CHECK(weather.barbs_cai() == 0);
  st.ppd = 600.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(weather.barbs_cai() == 1);   // only the one with a direction and some wind
}

TEST_CASE("plate cards: normal size near, smaller when zoomed out, also after a fit in a small map (build 81 fix2)")
{
  const auto ppd_at = [](double zoom) { return static_cast<float>(std::exp2(zoom) * mx::ui::k_map_zoom_tile_px / 360.0); };
  const double flight = mx::ui::k_plate_card_min_zoom_flight;
  // the fit was done at zoom 11: normal size there and closer, smaller further out
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(12.0), ppd_at(11.0), flight, true) == doctest::Approx(1.0f));
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(11.0), ppd_at(11.0), flight, true) == doctest::Approx(1.0f));
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(10.0), ppd_at(11.0), flight, true) == doctest::Approx(0.5f).epsilon(0.01));
  // a fit made in a small map (a tiny reference, zoom 6): the cards still shrink below zoom 10.3
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(10.3), ppd_at(6.0), flight, true) == doctest::Approx(1.0f).epsilon(0.01));
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(9.3), ppd_at(6.0), flight, true) == doctest::Approx(0.5f).epsilon(0.01));
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(8.3), ppd_at(6.0), flight, true) < 0.3f);
  // zooming out never makes them bigger
  float last = 2.0f;
  for (double zoom = 13.0; zoom >= 6.0; zoom -= 0.5)
  {
    const float scale = mx::ui::plate_card_scale_cai(ppd_at(zoom), ppd_at(6.0), flight, true);
    CHECK(scale <= last);
    last = scale;
  }
  // the Designer's map: normal size down to zoom 8.5
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(8.5), ppd_at(6.0), mx::ui::k_plate_card_min_zoom, true) == doctest::Approx(1.0f).epsilon(0.01));
  // the setting "cards keep their size"
  CHECK(mx::ui::plate_card_scale_cai(ppd_at(6.0), ppd_at(11.0), flight, false) == doctest::Approx(1.0f));
}

// 97 fix8: pinned, the cards keep their scale whatever the zoom; free again, they follow the zoom
TEST_CASE("plate: pinned cards keep their size (97 fix8)")
{
  const float fitted = 500.0f;
  const float now    = mx::ui::plate_card_scale_cai(250.0f, fitted, 0.0, true);   // half the fitted zoom
  CHECK(now == doctest::Approx(0.5f));
  const std::optional<float> pinned = now;
  CHECK(mx::ui::plate_cards_shown_scale_cai(mx::ui::plate_card_scale_cai(100.0f, fitted, 0.0, true), pinned) == doctest::Approx(0.5f));   // zoomed out
  CHECK(mx::ui::plate_cards_shown_scale_cai(mx::ui::plate_card_scale_cai(500.0f, fitted, 0.0, true), pinned) == doctest::Approx(0.5f));   // zoomed in
  CHECK(mx::ui::plate_cards_shown_scale_cai(mx::ui::plate_card_scale_cai(100.0f, fitted, 0.0, true), std::nullopt) == doctest::Approx(0.2f));   // free: the zoom's
}

// 97 fix8: the title gives way first (no id, then cut); the tools fold only when even that has no room
TEST_CASE("plate: the title row fits its tools (97 fix8)")
{
  using mx::ui::plate_title_fit;
  CHECK(mx::ui::plate_title_fit_cai(150.0f, 110.0f, 200.0f) == plate_title_fit::full);
  CHECK(mx::ui::plate_title_fit_cai(150.0f, 110.0f, 120.0f) == plate_title_fit::no_ident);
  CHECK(mx::ui::plate_title_fit_cai(150.0f, 110.0f, 60.0f) == plate_title_fit::cut);
  // 5 tools of 24 px: 120 px; the title keeps 60 px
  CHECK_FALSE(mx::ui::plate_tools_folded_cai(300.0f, 5, 24.0f, 60.0f));
  CHECK_FALSE(mx::ui::plate_tools_folded_cai(180.0f, 5, 24.0f, 60.0f));
  CHECK(mx::ui::plate_tools_folded_cai(170.0f, 5, 24.0f, 60.0f));
}

// 102 fix13 / fix15: a plate opens on its airport at zoom 9: the ppd for a zoom level (one level = x2)
TEST_CASE("plate: opens at zoom 9 (102 fix13, fix15)")
{
  CHECK(mx::ui::k_plate_open_zoom == doctest::Approx(9.0));
  CHECK(mx::ui::plate_ppd_for_zoom_cai(100.0, 7.0, 8.0) == doctest::Approx(200.0));
  CHECK(mx::ui::plate_ppd_for_zoom_cai(100.0, 12.0, 9.6) == doctest::Approx(100.0 * std::pow(2.0, -2.4)));   // closer in: back out to 9.6
}

// 102 fix14: a plate opens with its airport in the middle of the map's free part (left of the
// airport card), at zoom 9.6, wherever the map was before
TEST_CASE("plate: opens with its airport in the middle of the free map, zoom 9 (102 fix14, fix15)")
{
  plate_scene        sc(true);
  mx::ui::map_view_state st = sc.view.state_cai();
  st.center_lat = 10.6;   // the map somewhere else first
  st.center_lon = 20.9;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  sc.open_cai(proc_kind::approach, "I09");
  CHECK(sc.view.zoom_level_cai() == doctest::Approx(mx::ui::k_plate_open_zoom).epsilon(0.01));
  const ImVec2 airport = sc.airport_screen_cai();
  const ImVec2 o       = sc.view.origin_cai();
  const ImVec2 sz      = sc.view.size_cai();
  const float  free_w  = sz.x - (k_test_airport_w + 12.0f);
  CHECK(airport.x == doctest::Approx(o.x + free_w * 0.5f).epsilon(0.02));
  CHECK(airport.y == doctest::Approx(o.y + sc.view.visible_height_cai() * 0.5f).epsilon(0.05));
}


// 102 fix15: "Centre and zoom on the airport when a plate opens" off: the map stays; the main card
// keeps its own place on the paper, even outside the view (a note says to zoom out)
TEST_CASE("plate: auto zoom off leaves the map; the cards keep their own place (102 fix15)")
{
  mx::settings::settings_data settings;
  settings.plate_auto_zoom = false;
  plate_scene sc(true);
  sc.procs.set_settings_cai(&settings);
  mx::ui::map_view_state st = sc.view.state_cai();
  st.center_lat = 10.5;   // far from the airport, zoomed in close: the plate is off screen
  st.center_lon = 20.5;
  st.ppd        = static_cast<float>(mx::ui::plate_ppd_for_zoom_cai(st.ppd, sc.view.zoom_level_cai(), 13.0));
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  const auto before = sc.view.state_cai();
  mx::util::status_board_instance_cai().clear_cai();
  sc.open_cai(proc_kind::approach, "I09");
  CHECK(sc.view.state_cai().center_lat == doctest::Approx(before.center_lat));   // the map stayed
  CHECK(sc.view.state_cai().center_lon == doctest::Approx(before.center_lon));
  CHECK(sc.view.state_cai().ppd == doctest::Approx(before.ppd));
  // the main card was not pushed into the view: it is off screen with its paper
  const ImVec2 o  = sc.view.origin_cai();
  const ImVec2 sz = sc.view.size_cai();
  bool any_seen   = false;
  for (const auto& card : sc.cards_cai())
    any_seen = any_seen || (card.z > o.x && card.x < o.x + sz.x && card.w > o.y && card.y < o.y + sz.y);
  CHECK_FALSE(any_seen);
  const auto status = mx::util::status_board_instance_cai().view_cai();
  REQUIRE(status.info.has_value());
  CHECK(status.info->text.find("zoom out") != std::string::npos);
  // "Zoom to the plate" (forced) moves the map even so
  settings.plate_auto_zoom = true;
  sc.open_cai(proc_kind::approach, "I09");
  CHECK(sc.view.zoom_level_cai() == doctest::Approx(mx::ui::k_plate_open_zoom).epsilon(0.01));
}


// 102 fix18: in the column's main card the profile comes right after the briefing (the missed
// approach), above the descent table, so it shows without scrolling
TEST_CASE("plate: the column's main card: the profile after the briefing (102 fix18)")
{
  plate_scene sc(false, ImVec2(2400.0f, 700.0f));   // a wide map: the column layout
  sc.open_cai(proc_kind::approach, "I09");
  sc.ui->frames(3);
  REQUIRE(sc.procs.column_layout_cai());
  REQUIRE(sc.procs.column_bottom_y_cai() >= 0.0f);
  CHECK(sc.procs.column_bottom_y_cai() < sc.procs.column_descent_y_cai());
}

// 105 fix1: a map inside a page that scrolls (the Flight plan page's Wide / Full map): the wheel
// over the map zooms it, out as well as in, and the page does not scroll
TEST_CASE("map: the wheel over a map in a scrolling page zooms the map, not the page (105 fix1)")
{
  mx::map::world_data_loader_cai loader;   // never started: an empty map
  mx::ui::world_map_view_cai     view{ loader };
  mx::ui::map_view_state         st;
  st.center_lat = 10.0;
  st.center_lon = 20.0;
  st.ppd        = k_test_start_ppd;
  view.set_state_cai(st);
  static constexpr float k_page_map_h   = 400.0f;
  static constexpr float k_page_below_h = 1200.0f;   // the page is taller than the window
  float                  page_scroll    = 0.0f;
  ui_harness_cai ui([&] {
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Page", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::BeginChild("##map_box", ImVec2(0.0f, k_page_map_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    view.ui_draw_cai("scroll_test_map");
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(10.0f, k_page_below_h));
    page_scroll = ImGui::GetScrollY();
    ImGui::End();
  });
  ui.frames(2);
  const ImVec2 over_map(300.0f, 200.0f);
  const float  start_ppd = view.state_cai().ppd;
  ui.wheel(over_map, -3);   // out
  ui.frames(2);
  CHECK(view.state_cai().ppd < start_ppd);
  CHECK(page_scroll == 0.0f);
  ui.wheel(over_map, 3);    // in
  ui.frames(2);
  CHECK(page_scroll == 0.0f);
  // below the map the wheel still scrolls the page
  ui.wheel(ImVec2(300.0f, k_page_map_h + 100.0f), -3);
  ui.frames(2);
  CHECK(page_scroll > 0.0f);
}

// 116 fix5: the airways layer: by zoom, by level, names, one-way arrows, the route's airways
#include "ui/common/airway_layer.hpp"
#include "ui_snapshot.hpp"

TEST_CASE("map: the airways by zoom and level (116 fix5)")
{
  plate_scene sc;
  const char* const fixes = R"(I
1100 Version - made up for the Mission-X tests.

 10.000000 19.500000 AWYA1 ENRT ZZ 2105431
 10.000000 20.500000 AWYA2 ENRT ZZ 2105431
 10.300000 19.500000 AWYB1 ENRT ZZ 2105431
 10.300000 20.500000 AWYB2 ENRT ZZ 2105431
 40.000000 60.000000 FARAW ENRT ZZ 2105431
 41.000000 61.000000 FARAX ENRT ZZ 2105431
99
)";
  const char* const airways = R"(I
1100 Version - made up for the Mission-X tests.

AWYA1 ZZ 11 AWYA2 ZZ 11 N 1 50 180 V1
AWYB1 ZZ 11 AWYB2 ZZ 11 F 2 180 450 J2
FARAW ZZ 11 FARAX ZZ 11 N 1 50 180 V9
99
)";
  mx::nav::nav_index_cai index;
  index.load_text_cai(fixes, "", "", airways);
  mx::ui::airway_layer_cai layer;
  int                      levels = mx::nav::k_airway_level_low | mx::nav::k_airway_level_high;
  std::set<std::string>    route;
  sc.view.draw_layers = [&](ImDrawList* dl, bool) { layer.draw_cai(sc.view, dl, &index, levels, route); };
  mx::ui::map_view_state st;
  st.center_lat = 10.15;
  st.center_lon = 20.0;
  st.ppd        = 20.0f;
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(layer.drawn_cai() == 0);   // zoomed out: a blur
  st.ppd = 40.0f;   // lines (from zoom 5.5), no names yet (from zoom 6)
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(layer.drawn_cai() == 2);   // V1 and J2; V9 is far away
  CHECK(layer.labelled_cai() == 0);
  st.ppd = 60.0f;   // 116 fix6: names from zoom 6, once per airway
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  CHECK(layer.labelled_cai() == 2);
  CHECK(layer.arrows_cai() == 0);
  st.ppd = 250.0f;
  sc.view.set_state_cai(st);
  route = { "J2" };
  sc.ui->frames(2);
  CHECK(layer.drawn_cai() == 2);
  CHECK(layer.labelled_cai() == 2);
  CHECK(layer.arrows_cai() == 1);   // J2 is one way
  if (const auto dir = mx::test::snapshot_dir_cai(); !dir.empty())
    CHECK(mx::test::write_snapshot_cai(std::filesystem::path(dir) / "map_airways.ppm"));
  // 116 fix6: zoom 11.5: a segment far wider than the map: its name stays inside the view
  st.ppd        = static_cast<float>(std::exp2(11.5) * mx::ui::k_map_zoom_tile_px / 360.0);
  st.center_lon = 19.7;   // near V1's west end: its middle (20.0) is off screen
  sc.view.set_state_cai(st);
  sc.ui->frames(2);
  REQUIRE(layer.label_at_cai().count("V1") == 1);
  {
    const ImVec2 at     = layer.label_at_cai().at("V1");
    const ImVec2 origin = sc.view.origin_cai();
    const ImVec2 size   = sc.view.size_cai();
    CHECK(at.x > origin.x);
    CHECK(at.x < origin.x + size.x);
  }
  CHECK(mx::ui::airway_layer_cai::details_text_cai(index.airways_cai(), 1).find("J2 \xC2\xB7 High \xC2\xB7 FL180-FL450 \xC2\xB7 one way: AWYB1 to AWYB2") == 0);
  st.center_lon = 20.0;
  st.ppd        = 250.0f;
  sc.view.set_state_cai(st);
  // 116 fix8: a click on a name highlights the airway; again: off; a click on a line too; several
  {
    sc.ui->frames(2);
    REQUIRE(layer.label_at_cai().count("V1") == 1);
    CHECK(layer.click_cai(layer.label_at_cai().at("V1")));
    CHECK(layer.highlighted_cai().count("V1") == 1);
    sc.ui->frames(2);
    if (const auto dir = mx::test::snapshot_dir_cai(); !dir.empty())
      CHECK(mx::test::write_snapshot_cai(std::filesystem::path(dir) / "map_airways_marked.ppm"));
    const ImVec2 on_j2 = sc.view.to_screen_cai(10.3, 19.7);   // J2's line, away from its name
    CHECK(layer.click_cai(on_j2));
    CHECK(layer.highlighted_cai().size() == 2);
    CHECK(layer.click_cai(layer.label_at_cai().at("V1")));   // off again
    CHECK(layer.highlighted_cai().count("V1") == 0);
    CHECK_FALSE(layer.click_cai(sc.view.to_screen_cai(10.15, 20.3)));   // between the lines: not an airway's
    layer.clear_highlights_cai();
    CHECK(layer.highlighted_cai().empty());
  }
  levels = mx::nav::k_airway_level_high;
  sc.ui->frames(2);
  CHECK(layer.drawn_cai() == 1);    // high only
  CHECK(index.airways_cai().segments_in_box_cai(39.5, 41.5, 59.5, 61.5, mx::nav::k_airway_level_low).size() == 1);
  CHECK(index.airways_cai().segments_in_box_cai(39.5, 41.5, 59.5, 61.5, mx::nav::k_airway_level_high).empty());
}
