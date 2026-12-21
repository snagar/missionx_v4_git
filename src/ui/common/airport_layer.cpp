// ui/common/airport_layer.cpp
//
// Role:
//   The airports on the world map (see airport_layer.hpp).

#include "ui/common/airport_layer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/map/airport_start.hpp"
#include "ui/common/colors.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

// build 41: named colors (ui/common/colors.hpp)
const ImU32 k_col_ils        = color::u32_cai(color::mx_chart_blue);         // the airport has an ILS / LOC
const ImU32 k_col_no_ils     = color::u32_cai(color::mx_chart_magenta);
const ImU32 k_col_strip      = color::u32_cai(color::mx_chart_magenta, 0.67f);  // grass / dirt strips: lighter
const ImU32 k_col_halo       = color::u32_cai(color::white, 0.78f);           // under the symbols and labels
const ImU32 k_col_label      = color::u32_cai(color::mx_label_ink);
const ImU32 k_col_hover      = color::u32_cai(color::darkorange);
const ImU32 k_col_mark       = color::u32_cai(color::mx_copied_yellow);
const ImU32 k_col_rw_hard    = color::u32_cai(color::mx_runway_hard);
const ImU32 k_col_rw_soft    = color::u32_cai(color::mx_runway_soft);
const ImU32 k_col_rw_water   = color::u32_cai(color::mx_runway_water, 0.8f);
const ImU32 k_col_rw_line    = color::u32_cai(color::white, 0.86f);
const ImU32 k_col_selected   = color::u32_cai(color::mx_plane);
const ImU32 k_col_ramp_fits  = color::u32_cai(color::mx_ramp_fits);           // build 41: ramps on the map
const ImU32 k_col_ramp_other = color::u32_cai(color::mx_ramp_other, 0.55f);   // build 42: lighter, the suitable ones stand out
const ImU32 k_col_boundary   = color::u32_cai(color::mx_boundary, 0.8f);

// apt.dat surface codes: 1 asphalt, 2 concrete, 3 turf, 4 dirt, 5 gravel, 12 dry lakebed, 13 water, 14 snow
bool is_soft_surface_cai(int surface)
{
  return surface == 3 || surface == 4 || surface == 5 || surface == 12 || surface == 14;
}

std::string thousands_cai(int value)
{
  std::string digits = std::to_string(std::abs(value));
  std::string out;
  for (std::size_t i = 0; i < digits.size(); ++i)
  {
    if (i > 0 && (digits.size() - i) % 3 == 0)
      out += ',';
    out += digits[i];
  }
  return value < 0 ? "-" + out : out;
}

// -180..180
double wrap_cai(double lon)
{
  while (lon > 180.0)
    lon -= 360.0;
  while (lon < -180.0)
    lon += 360.0;
  return lon;
}

} // namespace

int airport_layer_cai::min_rank_for_ppd_cai(float ppd)
{
  for (int r = 0; r < static_cast<int>(k_airport_min_rank_ppd.size()); ++r)
    if (ppd >= k_airport_min_rank_ppd[static_cast<std::size_t>(r)])
      return r;
  return 5;
}

std::string airport_layer_cai::tooltip_text_cai(const mx::db::airport_row& row)
{
  std::string text = row.icao;
  if (!row.name.empty())
    text += " - " + row.name;
  if (!row.country.empty())
    text += " \xC2\xB7 " + row.country;   // " · "
  if (row.is_oilrig)
    text += " \xC2\xB7 oil rig";
  else if (row.ap_type == 17)
    text += " \xC2\xB7 heliport";
  else if (row.ap_type == 16)
    text += " \xC2\xB7 seaplane base";
  if (row.rw_max_m > 0)
    text += " \xC2\xB7 " + thousands_cai(row.rw_max_m) + " m" + (row.rw_hard_max_m > 0 ? "" : " (not hard)");
  if (row.has_ils)
    text += " \xC2\xB7 ILS";
  if (row.is_custom)
    text += " \xC2\xB7 custom scenery";
  return text;
}

void airport_layer_cai::set_source_cai(const std::filesystem::path& db_file, bool busy)
{
  if (busy || db_file != m_db_file)
  {
    // a build replaces the data: read it again when the build is done
    if (m_pending.valid())
      m_pending.wait();   // a read in flight ends first (short)
    m_pending = {};
    if (m_open)
      m_q.close_cai();
    m_open        = false;
    m_open_failed = false;
    m_rows.clear();
    m_runways.clear();
    m_ramps.clear();
    m_boundaries.clear();
    m_fetched_ramps      = false;
    m_fetched_boundaries = false;
    m_hovered_ramp.reset();
    m_runway_airports.clear();
    m_fetched_rank    = -1;
    m_fetched_runways = false;
    m_hovered.reset();
  }
  m_db_file = db_file;
  m_busy    = busy;
}

bool airport_layer_cai::ready_cai()
{
  if (m_open)
    return true;
  if (m_busy || m_open_failed || m_db_file.empty())
    return false;
  m_open        = m_q.open_reader_cai(m_db_file);
  m_open_failed = !m_open;   // tried once until the source changes
  return m_open;
}

// build 46: runs on a worker thread, with its own read-only connection
airport_layer_cai::fetch_result airport_layer_cai::run_fetch_cai(const std::filesystem::path& db_file, fetch_request rq)
{
  fetch_result           out;
  mx::db::xp_queries_cai q;
  if (!q.open_reader_cai(db_file))
    return out;
  const auto& f = rq.box;
  out.box       = f;
  // build 63 fix1: the airports (their rank and up) and, apart, the small places (rank 0): in one
  // read the many small ones were cut off by the row limit (the biggest come first)
  out.rows = q.airports_in_box_cai(f.min_lat, f.max_lat, f.min_lon, f.max_lon, std::max(1, rq.min_rank));
  if (rq.small)
  {
    auto small = q.airports_in_box_cai(f.min_lat, f.max_lat, f.min_lon, f.max_lon, 0, mx::db::k_box_default_limit, 0);
    out.rows.insert(out.rows.end(), std::make_move_iterator(small.begin()), std::make_move_iterator(small.end()));
  }
  if (rq.runways)
    out.runways = q.runways_in_box_cai(f.min_lat, f.max_lat, f.min_lon, f.max_lon);
  if (rq.boundaries)
    for (auto& [id, text] : q.boundaries_in_box_cai(f.min_lat, f.max_lat, f.min_lon, f.max_lon))
      if (auto pts = mx::map::parse_boundary_cai(text); !pts.empty())
        out.boundaries.emplace_back(id, std::move(pts));
  if (rq.ramps)
    out.ramps = q.ramps_in_box_cai(f.min_lat, f.max_lat, f.min_lon, f.max_lon);
  return out;
}

void airport_layer_cai::fetch_cai(const world_map_view_cai::view_box& box, int min_rank, bool with_runways, bool small)
{
  if (m_pending.valid())
    return;   // one read at a time; the next frame asks again if the view still needs it
  // the box read: 50% larger on each side, so a small pan does not read again
  const double w = box.max_lon - box.min_lon;
  const double h = box.max_lat - box.min_lat;
  world_map_view_cai::view_box f;
  f.min_lat = std::max(-90.0, box.min_lat - h * k_airport_fetch_pad);
  f.max_lat = std::min(90.0, box.max_lat + h * k_airport_fetch_pad);
  f.min_lon = box.min_lon - w * k_airport_fetch_pad;
  f.max_lon = box.max_lon + w * k_airport_fetch_pad;

  fetch_request rq;
  rq.box = f;
  if (f.max_lon - f.min_lon >= 360.0)
  {
    rq.box.min_lon = -180.0;
    rq.box.max_lon = 180.0;
  }
  else
  {
    rq.box.min_lon = wrap_cai(f.min_lon);   // min > max: the box crosses the date line
    rq.box.max_lon = wrap_cai(f.max_lon);
  }
  rq.min_rank   = min_rank;
  rq.small      = small;
  rq.runways    = with_runways;
  rq.boundaries = m_last_ppd >= k_boundary_ppd;
  rq.ramps      = m_last_ppd >= k_ramp_ppd;

  // what is asked for counts as read (no new request every frame); the data comes later
  m_fetched            = f;
  m_fetched_rank       = min_rank;
  m_fetched_small      = small;
  m_fetched_runways    = rq.runways;
  m_fetched_boundaries = rq.boundaries;
  m_fetched_ramps      = rq.ramps;
  m_pending            = std::async(std::launch::async, &airport_layer_cai::run_fetch_cai, m_db_file, rq);
}

// build 46: the worker's result, when it is ready (never waits)
void airport_layer_cai::take_fetch_cai()
{
  if (!m_pending.valid() || m_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  fetch_result r = m_pending.get();
  m_rows       = std::move(r.rows);
  m_runways    = std::move(r.runways);
  m_boundaries = std::move(r.boundaries);
  m_ramps      = std::move(r.ramps);
  m_runway_airports.clear();
  for (const auto& rw : m_runways)
    m_runway_airports.insert(rw.airport_id);
}

void airport_layer_cai::mark_cai(const mx::db::airport_row& row)
{
  m_marked    = row;
  m_marked_at = ImGui::GetTime();
}

std::optional<airport_details> airport_layer_cai::details_cai(const mx::db::airport_row& row)
{
  if (!ready_cai())
    return std::nullopt;
  airport_details d;
  d.row     = row;
  d.runways = m_q.runways_cai(row.id);
  d.ramps   = m_q.ramps_cai(row.id);
  d.ils     = m_q.ils_cai(row.icao);
  d.freqs   = m_q.freqs_cai(row.id);
  return d;
}

void airport_layer_cai::draw_runways_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from)
{
  const float ppd = view.state_cai().ppd;
  const ImVec2 o  = view.origin_cai();
  const ImVec2 sz = view.size_cai();
  struct number_at
  {
    ImVec2      at;
    std::string text;
  };
  std::vector<number_at> numbers;
  for (const auto& w : m_runways)
  {
    if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
    {
      m_limited = true;
      return;
    }
    const ImVec2 a = view.to_screen_cai(w.lat1, w.lon1);
    const ImVec2 b = view.to_screen_cai(w.lat2, w.lon2);
    if (std::max(a.x, b.x) < o.x || std::min(a.x, b.x) > o.x + sz.x || std::max(a.y, b.y) < o.y || std::min(a.y, b.y) > o.y + sz.y)
      continue;
    const float dx  = b.x - a.x;
    const float dy  = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f)
      continue;
    const float  ux = dx / len;
    const float  uy = dy / len;
    // the width on screen: meters to degrees of latitude, then pixels (at least 2 px)
    const float  half = std::max(k_runway_min_width_px, static_cast<float>(w.width_m / 111320.0) * ppd) * 0.5f;
    const ImVec2 n(-uy * half, ux * half);
    const ImU32  col = w.code == 101 || w.surface == 13 ? k_col_rw_water : (is_soft_surface_cai(w.surface) ? k_col_rw_soft : k_col_rw_hard);
    dl->AddQuadFilled(ImVec2(a.x + n.x, a.y + n.y), ImVec2(b.x + n.x, b.y + n.y), ImVec2(b.x - n.x, b.y - n.y), ImVec2(a.x - n.x, a.y - n.y), col);
    if (half >= 3.0f)
      dl->AddLine(ImVec2(a.x + ux * half, a.y + uy * half), ImVec2(b.x - ux * half, b.y - uy * half), k_col_rw_line, 1.0f);
    if (len >= k_runway_numbers_px)
    {
      // the number just outside each end, on the runway's line
      const float gap = 4.0f;
      numbers.push_back({ ImVec2(a.x - ux * gap, a.y - uy * gap), w.end1 });
      numbers.push_back({ ImVec2(b.x + ux * gap, b.y + uy * gap), w.end2 });
    }
  }
  // the numbers on top of every runway
  for (const auto& nb : numbers)
  {
    if (nb.text.empty())
      continue;
    const ImVec2 ts = ImGui::CalcTextSize(nb.text.c_str());
    // centred on the point, then pushed out by half the text so it does not cover the runway
    const ImVec2 at(nb.at.x - ts.x * 0.5f, nb.at.y - ts.y * 0.5f);
    dl->AddRectFilled(ImVec2(at.x - 2.0f, at.y), ImVec2(at.x + ts.x + 2.0f, at.y + ts.y), k_col_halo, 2.0f);
    dl->AddText(at, k_col_label, nb.text.c_str());
  }
}

std::optional<mx::db::airport_row> airport_layer_cai::airport_by_id_cai(std::int64_t id) const
{
  for (const auto& a : m_rows)
    if (a.id == id)
      return a;
  return std::nullopt;
}

std::optional<mx::db::ramp_row> airport_layer_cai::ramp_near_cai(double lat, double lon, double within_m)
{
  if (!ready_cai())
    return std::nullopt;
  const double dlat = within_m / 111320.0;
  const double dlon = dlat / std::max(0.05, std::cos(lat * 3.14159265358979323846 / 180.0));
  std::optional<mx::db::ramp_row> best;
  double                          best_m = within_m;
  for (const auto& r : m_q.ramps_in_box_cai(lat - dlat, lat + dlat, lon - dlon, lon + dlon, 50))
  {
    const double dy = (r.lat - lat) * 111320.0;
    const double dx = (r.lon - lon) * 111320.0 * std::cos(lat * 3.14159265358979323846 / 180.0);
    const double m  = std::sqrt(dx * dx + dy * dy);
    if (m <= best_m)
    {
      best_m = m;
      best   = r;
    }
  }
  return best;
}

std::optional<mx::db::airport_row> airport_layer_cai::airport_of_ramp_cai(const mx::db::ramp_row& ramp)
{
  if (!ready_cai())
    return std::nullopt;
  if (auto a = airport_by_id_cai(ramp.airport_id))
    return a;
  for (const auto& a : m_q.airports_near_cai(ramp.lat, ramp.lon, 0.0, 5.0, mx::db::airport_filter{}, 20))
    if (a.id == ramp.airport_id)
      return a;
  return std::nullopt;
}

std::string airport_layer_cai::boundary_cai(std::int64_t airport_id)
{
  return ready_cai() ? m_q.boundary_cai(airport_id) : std::string{};
}

void airport_layer_cai::draw_marks_cai(world_map_view_cai& view, ImDrawList* dl)
{
  if (m_mark_target)
  {
    // the selected leg's target: a flag above the point
    const ImVec2 p  = view.to_screen_cai(m_mark_target->lat, m_mark_target->lon);
    const ImVec2 ts = ImGui::CalcTextSize(ICON_FA_FLAG_CHECKERED);
    dl->AddCircleFilled(p, 3.0f, k_col_selected, 8);
    dl->AddRectFilled(ImVec2(p.x - ts.x * 0.5f - 3.0f, p.y - ts.y - 10.0f), ImVec2(p.x + ts.x * 0.5f + 3.0f, p.y - 4.0f), k_col_halo, 3.0f);
    dl->AddText(ImVec2(p.x - ts.x * 0.5f, p.y - ts.y - 8.0f), k_col_label, ICON_FA_FLAG_CHECKERED);
  }
  if (m_mark_selected)
  {
    // the ramp picked in the panel or on the map: a thick ring and its name
    const ImVec2 p = view.to_screen_cai(m_mark_selected->lat, m_mark_selected->lon);
    dl->AddCircle(p, 16.0f, k_col_halo, 24, 5.0f);
    dl->AddCircle(p, 16.0f, k_col_selected, 24, 3.0f);
    if (!m_mark_selected->name.empty())
    {
      const ImVec2 ts = ImGui::CalcTextSize(m_mark_selected->name.c_str());
      const ImVec2 at(p.x - ts.x * 0.5f, p.y + 19.0f);
      dl->AddRectFilled(ImVec2(at.x - 4.0f, at.y - 1.0f), ImVec2(at.x + ts.x + 4.0f, at.y + ts.y + 1.0f), k_col_selected, 3.0f);
      dl->AddText(at, color::u32_cai(color::white), m_mark_selected->name.c_str());
    }
  }
}

void airport_layer_cai::draw_boundaries_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from)
{
  std::vector<ImVec2> pts;
  for (const auto& [id, poly] : m_boundaries)
  {
    if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
    {
      m_limited = true;
      return;
    }
    pts.clear();
    for (const auto& [la, lo] : poly)
      pts.push_back(view.to_screen_cai(la, lo));
    dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), k_col_boundary, ImDrawFlags_Closed, id == m_selected_id ? 2.0f : 1.0f);
  }
}

void airport_layer_cai::draw_ramps_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from, bool hovered, const airport_layer_options& opt)
{
  constexpr float k_rad   = 3.14159265f / 180.0f;
  const ImVec2    o       = view.origin_cai();
  const ImVec2    sz      = view.size_cai();
  const ImVec2    mouse   = ImGui::GetIO().MousePos;
  float           best_d2 = k_ramp_hover_px * k_ramp_hover_px;
  const mx::db::ramp_row* best = nullptr;
  ImVec2                  best_at{ 0, 0 };
  // build 42: the symbol grows with the zoom; names once there is room
  const float  ppd   = view.state_cai().ppd;
  const float  sz_px = std::clamp(k_ramp_min_px * ppd / k_ramp_ppd, k_ramp_min_px, k_ramp_max_px);
  const bool   names = ppd >= k_ramp_names_ppd && opt.show_labels;
  for (const auto& r : m_ramps)
  {
    const ImVec2 p = view.to_screen_cai(r.lat, r.lon);
    if (p.x < o.x - 8.0f || p.y < o.y - 8.0f || p.x > o.x + sz.x + 8.0f || p.y > o.y + sz.y + 8.0f)
      continue;
    if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
    {
      m_limited = true;
      break;
    }
    const bool  fits = mx::map::ramp_fits_cai(r, opt.category);
    const ImU32 col  = fits ? k_col_ramp_fits : k_col_ramp_other;
    if (r.is_helipad)
    {
      const float rad = sz_px * 0.75f;
      dl->AddCircleFilled(p, rad, k_col_halo, 12);
      dl->AddCircle(p, rad, col, 12, 1.2f);
      const float  fs = std::max(ImGui::GetFontSize() * 0.7f, rad * 1.2f);
      const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, "H");
      dl->AddText(ImGui::GetFont(), fs, ImVec2(p.x - ts.x * 0.5f, p.y - ts.y * 0.5f), col, "H");
    }
    else
    {
      // a wedge pointing along the ramp's heading (screen y grows downwards)
      const float  h = static_cast<float>(r.heading_deg) * k_rad;
      const ImVec2 f(std::sin(h), -std::cos(h));
      const ImVec2 s(-f.y, f.x);
      const float  a = sz_px;          // tip
      const float  b = sz_px * 0.62f;  // back and half width
      const ImVec2 tip(p.x + f.x * a, p.y + f.y * a);
      const ImVec2 l(p.x - f.x * b + s.x * b, p.y - f.y * b + s.y * b);
      const ImVec2 rr(p.x - f.x * b - s.x * b, p.y - f.y * b - s.y * b);
      dl->AddTriangleFilled(tip, l, rr, col);
      dl->AddTriangle(tip, l, rr, k_col_halo, 1.0f);
    }
    if (names && !r.name.empty())
    {
      const ImVec2 ts = ImGui::CalcTextSize(r.name.c_str());
      const ImVec2 at(p.x + sz_px + 2.0f, p.y - ts.y * 0.5f);
      // fix2: placed after the airport labels (they come first), through the map's shared list
      m_pending_names.push_back({ at, r.name, fits });
    }
    if (hovered)
    {
      const float dx = p.x - mouse.x;
      const float dy = p.y - mouse.y;
      const float d2 = dx * dx + dy * dy;
      if (d2 <= std::max(best_d2, sz_px * sz_px))
      {
        best_d2 = d2;
        best    = &r;
        best_at = p;
      }
    }
  }
  if (best != nullptr)
  {
    m_hovered_ramp = *best;
    dl->AddCircle(best_at, 10.0f, k_col_hover, 16, 2.0f);
    std::string tip = best->name.empty() ? std::string(best->is_helipad ? "Helipad" : "Ramp") : best->name;
    if (const auto ap = airport_by_id_cai(best->airport_id))
      tip = ap->icao + ": " + tip;
    if (!best->for_planes.empty())
      tip += "  (" + best->for_planes + ")";
    if (!best->width_code.empty())
      tip += "  size " + best->width_code;
    tip += mx::map::ramp_fits_cai(*best, opt.category) ? "" : "\nMay not suit the mission's plane type";
    tip += "\nClick: start here, park here, copy";
    m_tooltip = tip;   // build 63: shown after the passes
  }
}

std::vector<mx::db::airport_row> airport_layer_cai::search_cai(const std::string& text)
{
  if (!ready_cai())
    return {};
  return m_q.airports_search_cai(text);
}

void airport_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const airport_layer_options& opt, airport_pass pass)
{
  // build 63: the first pass of a frame resets; the read happens once a frame
  const int  frame       = ImGui::GetFrameCount();
  const bool first_pass  = frame != m_pass_frame;
  const bool main_pass   = pass == airport_pass::main;
  if (first_pass)
  {
    m_pass_frame = frame;
    m_drawn      = 0;
    m_limited    = false;
    m_hovered.reset();
    m_hovered_ramp.reset();
    m_tooltip.clear();
  }
  if (!ready_cai())
    return;

  // fix2: the selected mark's name is placed before every other label
  if (main_pass)
    m_pending_names.clear();
  if (main_pass && m_mark_selected && !m_mark_selected->name.empty())
  {
    const ImVec2 p  = view.to_screen_cai(m_mark_selected->lat, m_mark_selected->lon);
    const ImVec2 ts = ImGui::CalcTextSize(m_mark_selected->name.c_str());
    view.force_label_cai(ImVec4(p.x - ts.x * 0.5f - 4.0f, p.y + 18.0f, p.x + ts.x * 0.5f + 4.0f, p.y + 20.0f + ts.y));
  }

  // step 1: read the box when the view left the last one, or other ranks are needed
  const float ppd      = view.state_cai().ppd;
  // build 63: each pass has its own "show from"; the read covers both
  const int   main_rank  = std::max(1, min_rank_for_ppd_cai(ppd * detail_factor_cai(opt.detail_shift)));
  const bool  small_seen = opt.show_heliports && ppd * detail_factor_cai(opt.small_detail_shift) >= k_airport_min_rank_ppd[0];
  const int   min_rank   = main_rank;   // fix1: the small places are read apart (small_seen)
  const auto  box      = view.view_box_cai();
  const bool  inside   = (m_fetched.max_lon - m_fetched.min_lon >= 360.0 || (box.min_lon >= m_fetched.min_lon && box.max_lon <= m_fetched.max_lon)) &&
                      box.min_lat >= m_fetched.min_lat && box.max_lat <= m_fetched.max_lat;
  const bool  with_runways = ppd >= k_runway_ppd;
  m_last_ppd               = ppd;
  if (first_pass)
  {
    if (min_rank != m_fetched_rank || small_seen != m_fetched_small || !inside || with_runways != m_fetched_runways
        || (ppd >= k_boundary_ppd) != m_fetched_boundaries ||
        (ppd >= k_ramp_ppd) != m_fetched_ramps)
      fetch_cai(box, min_rank, with_runways, small_seen);
    take_fetch_cai();
  }

  // step 2: the symbols, small ranks first so the big ones are on top
  const ImVec2 o        = view.origin_cai();
  const ImVec2 sz       = view.size_cai();
  const ImVec2 mouse    = ImGui::GetIO().MousePos;
  const int    vtx_from = dl->VtxBuffer.Size;
  float        best_d2  = k_airport_hover_px * k_airport_hover_px;
  const mx::db::airport_row* best = nullptr;
  ImVec2                     best_at{ 0, 0 };
  struct placed
  {
    const mx::db::airport_row* row;
    ImVec2                     at;
    float                      radius;
  };
  std::vector<placed> shown;
  shown.reserve(m_rows.size());
  if (main_pass && m_fetched_boundaries)
    draw_boundaries_cai(view, dl, vtx_from);
  if (main_pass && with_runways)
    draw_runways_cai(view, dl, vtx_from);
  if (main_pass && m_fetched_ramps)
    draw_ramps_cai(view, dl, vtx_from, hovered, opt);
  ImFont*     font      = ImGui::GetFont();
  const float icon_size = ImGui::GetFontSize() * 0.8f;

  for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it)
  {
    const auto& a = *it;
    if (a.rank == 1 && !opt.show_strips)
      continue;
    // build 63: rank 0 in the small places' pass, the others in the airports' pass
    if (main_pass ? (a.rank == 0 || a.rank < main_rank) : (a.rank != 0 || !small_seen))
      continue;
    const ImVec2 p = view.to_screen_cai(a.lat, a.lon);
    if (p.x < o.x - 10.0f || p.y < o.y - 10.0f || p.x > o.x + sz.x + 10.0f || p.y > o.y + sz.y + 10.0f)
      continue;
    if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
    {
      m_limited = true;
      break;
    }
    const ImU32 col    = a.rank == 1 ? k_col_strip : (a.has_ils ? k_col_ils : k_col_no_ils);
    float       radius = 3.0f;
    if (with_runways && m_runway_airports.count(a.id) > 0)
    {
      // build 40: drawn by its runways; a small dot keeps a place to point at and click
      dl->AddCircleFilled(p, 3.0f, col, 8);
      radius = 12.0f;
      ++m_drawn;
      shown.push_back({ &a, p, radius });
      if (hovered)
      {
        const float dx = p.x - mouse.x;
        const float dy = p.y - mouse.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= std::max(best_d2, radius * radius))
        {
          best_d2 = d2;
          best    = &a;
          best_at = p;
        }
      }
      continue;
    }
    switch (a.rank)
    {
      case 5:
        dl->AddCircleFilled(p, 5.0f, col, 12);
        dl->AddCircle(p, 8.5f, col, 16, 2.0f);
        radius = 9.0f;
        break;
      case 4:
        dl->AddCircleFilled(p, 5.0f, k_col_halo, 10);
        dl->AddCircleFilled(p, 4.0f, col, 10);
        radius = 5.0f;
        break;
      case 3:
        dl->AddCircleFilled(p, 4.0f, k_col_halo, 8);
        dl->AddCircleFilled(p, 3.0f, col, 8);
        radius = 4.0f;
        break;
      case 2:
        dl->AddCircle(p, 3.0f, col, 8, 1.5f);
        radius = 4.0f;
        break;
      case 1:
        dl->AddCircle(p, 2.5f, col, 8, 1.0f);
        radius = 3.0f;
        break;
      default:
      {
        if (a.is_oilrig)
        {
          dl->AddRectFilled(ImVec2(p.x - 3.0f, p.y - 3.0f), ImVec2(p.x + 3.0f, p.y + 3.0f), col);
          radius = 4.0f;
        }
        else if (a.ap_type == 16)
        {
          const ImVec2 ts = font->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, ICON_FA_ANCHOR);
          dl->AddText(font, icon_size, ImVec2(p.x - ts.x * 0.5f, p.y - ts.y * 0.5f), col, ICON_FA_ANCHOR);
          radius = ts.x * 0.5f;
        }
        else
        {
          // heliport: H in a circle
          const float  r  = icon_size * 0.6f;
          const ImVec2 ts = font->CalcTextSizeA(icon_size * 0.8f, FLT_MAX, 0.0f, "H");
          dl->AddCircleFilled(p, r, k_col_halo, 10);
          dl->AddCircle(p, r, col, 10, 1.2f);
          dl->AddText(font, icon_size * 0.8f, ImVec2(p.x - ts.x * 0.5f, p.y - ts.y * 0.5f), col, "H");
          radius = r;
        }
        break;
      }
    }
    ++m_drawn;
    shown.push_back({ &a, p, radius });
    if (hovered)
    {
      const float dx = p.x - mouse.x;
      const float dy = p.y - mouse.y;
      const float d2 = dx * dx + dy * dy;
      if (d2 <= std::max(best_d2, radius * radius))
      {
        best_d2 = d2;
        best    = &a;
        best_at = p;
      }
    }
  }

  // step 3: the labels, big airports first; one that would overlap a placed label is skipped
  const mx::db::airport_row* label_hit = nullptr;   // build 62: the airport whose label is under the mouse
  ImVec2                     label_hit_at{ 0.0f, 0.0f };
  if (opt.show_labels)
  {
    int placed = 0;
    for (auto it = shown.rbegin(); it != shown.rend() && placed < k_airport_max_labels; ++it)
    {
      const auto& a = *it->row;
      const float label_ppd = ppd * detail_factor_cai(main_pass ? opt.detail_shift : opt.small_detail_shift);   // build 63
      if (a.icao.empty() || label_ppd < k_airport_label_ppd[static_cast<std::size_t>(std::clamp(a.rank, 0, 5))])
        continue;
      const ImVec2 ts = ImGui::CalcTextSize(a.icao.c_str());
      const ImVec2 at(it->at.x + it->radius + 3.0f, it->at.y - ts.y * 0.5f);
      const ImVec4 r(at.x - 1.0f, at.y, at.x + ts.x + 1.0f, at.y + ts.y);
      if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
      {
        m_limited = true;
        break;
      }
      if (!view.claim_label_cai(r))   // fix2: the map's shared list (mission labels first)
        continue;
      ++placed;
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.z, r.w), k_col_halo, 2.0f);
      dl->AddText(at, k_col_label, a.icao.c_str());
      // build 62: a label is clickable like its symbol (the airport panel, zoomed to it)
      const ImVec2 mp = ImGui::GetIO().MousePos;
      if (hovered && label_hit == nullptr && mp.x >= r.x && mp.x < r.z && mp.y >= r.y && mp.y < r.w)
      {
        label_hit    = it->row;
        label_hit_at = it->at;
        dl->AddRect(ImVec2(r.x - 1.0f, r.y - 1.0f), ImVec2(r.z + 1.0f, r.w + 1.0f), k_col_hover, 2.0f, 0, 1.5f);
      }
    }
  }

  // fix2: the ramp names, where they still fit
  for (const auto& nm : main_pass ? m_pending_names : std::vector<pending_name>{})
  {
    const ImVec2 ts = ImGui::CalcTextSize(nm.text.c_str());
    const ImVec4 lbl(nm.at.x - 1.0f, nm.at.y, nm.at.x + ts.x + 1.0f, nm.at.y + ts.y);
    if (!view.claim_label_cai(lbl))
      continue;
    dl->AddRectFilled(ImVec2(lbl.x, lbl.y), ImVec2(lbl.z, lbl.w), k_col_halo, 2.0f);
    dl->AddText(nm.at, nm.fits ? k_col_label : k_col_ramp_other, nm.text.c_str());
  }
  m_pending_names.clear();

  // step 4: the found airport pulses for a few seconds
  const double since = ImGui::GetTime() - m_marked_at;
  if (main_pass && m_marked && since < static_cast<double>(k_airport_focus_mark_s))
  {
    const ImVec2 p = view.to_screen_cai(m_marked->lat, m_marked->lon);
    const float  t = static_cast<float>(std::fmod(since, 1.0));
    dl->AddCircle(p, 8.0f + t * 18.0f, k_col_mark, 24, 3.0f * (1.0f - t) + 1.0f);
  }

  if (main_pass)
    draw_marks_cai(view, dl);

  // build 40: the airport the panel shows
  if (main_pass && m_selected_id != 0)
    for (const auto& a : m_rows)
      if (a.id == m_selected_id)
      {
        dl->AddCircle(view.to_screen_cai(a.lat, a.lon), 14.0f, k_col_selected, 20, 2.5f);
        break;
      }

  // step 5: the airport under the mouse (a ramp under it wins); build 62: else its label
  if (best == nullptr && label_hit != nullptr)
  {
    best    = label_hit;
    best_at = label_hit_at;
  }
  if (best != nullptr && !m_hovered_ramp)
  {
    m_hovered = *best;   // a later pass (the layer on top) wins
    dl->AddCircle(best_at, 11.0f, k_col_hover, 16, 2.0f);
    m_tooltip = tooltip_text_cai(*best);
  }
}

// build 63: one tooltip after the passes (the airport or the ramp under the mouse)
void airport_layer_cai::ui_hover_tooltip_cai() const
{
  if (!m_tooltip.empty())
    ui_tooltip_cai(m_tooltip.c_str());
}

} // namespace mx::ui
