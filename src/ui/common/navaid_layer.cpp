// =====================================================================================
// src/ui/common/navaid_layer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 72: see navaid_layer.hpp.
// =====================================================================================

#include "ui/common/navaid_layer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"

namespace mx::ui
{

namespace
{

const ImU32 k_col_vor   = IM_COL32(25, 80, 165, 255);    // blue
const ImU32 k_col_ndb   = IM_COL32(140, 60, 120, 255);   // plum
const ImU32 k_col_halo  = IM_COL32(255, 255, 255, 200);

double wrap_lon_cai(double lon)
{
  while (lon > 180.0)
    lon -= 360.0;
  while (lon < -180.0)
    lon += 360.0;
  return lon;
}

float detail_factor_cai(int shift)
{
  return std::ldexp(1.0f, std::clamp(shift, -3, 3));
}

// "117.40" / "362" (an NDB in kHz)
std::string freq_text_cai(const mx::db::navaid_row& row)
{
  return row.code == 2 ? fmt::format("{}", row.freq) : fmt::format("{:.2f}", row.freq / 100.0);
}

void draw_symbol_cai(ImDrawList* dl, ImVec2 at, const mx::db::navaid_row& row)
{
  const float radius = k_navaid_symbol_px;
  if (row.code == 2)   // NDB: a ring of dots and a centre dot
  {
    for (int dot = 0; dot < 10; ++dot)
    {
      const float angle = static_cast<float>(dot) * 0.6283185f;
      dl->AddCircleFilled(ImVec2(at.x + std::cos(angle) * radius, at.y + std::sin(angle) * radius), 1.1f, k_col_ndb);
    }
    dl->AddCircleFilled(at, 1.8f, k_col_ndb);
    return;
  }
  const bool vor = row.code == 3;
  const bool dme = row.code != 3 || row.type.find("DME") != std::string::npos || row.type.find("TAC") != std::string::npos;
  if (dme)   // DME: a square (around the VOR's hexagon for a VOR-DME)
  {
    const float half = vor ? radius + 1.5f : radius * 0.8f;
    dl->AddRect(ImVec2(at.x - half, at.y - half), ImVec2(at.x + half, at.y + half), k_col_vor, 0.0f, 0, 1.3f);
  }
  if (vor)   // VOR: a hexagon and a centre dot
  {
    ImVec2 corners[6];
    for (int corner = 0; corner < 6; ++corner)
    {
      const float angle = static_cast<float>(corner) * 1.0471976f;
      corners[corner]   = ImVec2(at.x + std::cos(angle) * radius, at.y + std::sin(angle) * radius);
    }
    dl->AddPolyline(corners, 6, k_col_vor, ImDrawFlags_Closed, 1.4f);
  }
  dl->AddCircleFilled(at, 1.6f, k_col_vor);
}

} // namespace

navaid_layer_cai::~navaid_layer_cai()
{
  if (m_pending.valid())
    m_pending.wait();
  if (m_ils_pending.valid())
    m_ils_pending.wait();
}

void navaid_layer_cai::set_source_cai(const std::filesystem::path& db_file, bool busy)
{
  if (m_test_rows)
    return;
  if (db_file != m_db_file || busy != m_busy)
  {
    m_db_file = db_file;
    m_busy    = busy;
    m_fetched.reset();   // read again from the new source
    m_ils_fetched.reset();
  }
}

void navaid_layer_cai::set_rows_for_test_cai(std::vector<mx::db::navaid_row> rows)
{
  m_test_rows = true;
  m_rows      = std::move(rows);
}

void navaid_layer_cai::set_ils_rows_for_test_cai(std::vector<mx::db::navaid_row> rows)
{
  m_test_rows = true;
  m_ils       = std::move(rows);
}

// build 73: each ILS / LOC: its course line outbound from the antenna (k_ils_line_nm), a narrow
// feather, and closer in "ident frequency course" at the outer end. The read is the navaids' one
// (the navaids part reads it; zoomed out of navaids, the lines ask for it themselves).
void navaid_layer_cai::draw_ils_cai(world_map_view_cai& view, ImDrawList* dl, int detail_shift, const std::optional<std::string>& only_ident)
{
  m_ils_drawn     = 0;
  const float ppd = view.state_cai().ppd * detail_factor_cai(detail_shift);
  // build 76: from zoom level k_ils_line_zoom (the status bar's zoom), its own read
  const float line_ppd  = static_cast<float>(std::exp2(k_ils_line_zoom) * k_map_zoom_tile_px / 360.0);
  const float label_ppd = static_cast<float>(std::exp2(k_ils_label_zoom) * k_map_zoom_tile_px / 360.0);
  if (ppd < line_ppd)
    return;
  if (!m_test_rows)
  {
    if (m_ils_pending.valid() && m_ils_pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
      m_ils = m_ils_pending.get();
    const auto box    = view.view_box_cai();
    const bool inside = m_ils_fetched && box.min_lat >= m_ils_fetched->min_lat && box.max_lat <= m_ils_fetched->max_lat
                        && box.min_lon >= m_ils_fetched->min_lon && box.max_lon <= m_ils_fetched->max_lon;
    if (!inside && !m_ils_pending.valid() && !m_busy && !m_db_file.empty())
    {
      // the view plus the line's length (a localizer just outside still draws into it)
      const double pad = k_ils_line_nm / 60.0 + 0.1;
      world_map_view_cai::view_box ask{ box.min_lat - pad, box.max_lat + pad, wrap_lon_cai(box.min_lon - pad * 2.0), wrap_lon_cai(box.max_lon + pad * 2.0) };
      m_ils_fetched = world_map_view_cai::view_box{ box.min_lat - pad, box.max_lat + pad, box.min_lon - pad * 2.0, box.max_lon + pad * 2.0 };
      m_ils_pending = std::async(std::launch::async, &navaid_layer_cai::run_ils_fetch_cai, m_db_file, ask);
    }
  }
  const ImVec2 origin = view.origin_cai();
  const ImVec2 size   = view.size_cai();
  const ImU32  ink    = IM_COL32(40, 115, 60, 230);
  const ImU32  fill   = IM_COL32(40, 115, 60, 40);
  for (const auto& ils : m_ils)
  {
    if (only_ident && ils.ident != *only_ident)
      continue;   // build 74: only the open plate's
    const mx::engine::geo_point antenna{ ils.lat, ils.lon };
    const double outbound = ils.bearing_deg + 180.0;
    const auto   end_mid  = mx::engine::destination_cai(antenna, outbound, k_ils_line_nm * mx::engine::k_m_per_nm);
    const auto   end_left = mx::engine::destination_cai(antenna, outbound - k_ils_feather_deg, k_ils_line_nm * mx::engine::k_m_per_nm);
    const auto   end_rght = mx::engine::destination_cai(antenna, outbound + k_ils_feather_deg, k_ils_line_nm * mx::engine::k_m_per_nm);
    const ImVec2 at       = view.to_screen_cai(ils.lat, ils.lon);
    const ImVec2 mid      = view.to_screen_cai(end_mid.lat, end_mid.lon);
    const float  min_x = std::min(at.x, mid.x), max_x = std::max(at.x, mid.x), min_y = std::min(at.y, mid.y), max_y = std::max(at.y, mid.y);
    if (max_x < origin.x || max_y < origin.y || min_x > origin.x + size.x || min_y > origin.y + size.y)
      continue;
    const ImVec2 left  = view.to_screen_cai(end_left.lat, end_left.lon);
    const ImVec2 right = view.to_screen_cai(end_rght.lat, end_rght.lon);
    dl->AddTriangleFilled(at, left, right, fill);
    dl->AddLine(at, left, ink, 1.0f);
    dl->AddLine(at, right, ink, 1.0f);
    dl->AddLine(at, mid, ink, 1.8f);
    ++m_ils_drawn;
    if (!view.show_labels || ppd < label_ppd)
      continue;
    const std::string text = fmt::format("{} {:.2f} {:03.0f}\xC2\xB0T", ils.ident, ils.freq / 100.0, ils.bearing_deg);
    const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
    const ImVec2      pos(mid.x - ts.x * 0.5f, mid.y + 4.0f);
    const ImVec4      box(pos.x - 2.0f, pos.y, pos.x + ts.x + 2.0f, pos.y + ts.y);
    if (!view.claim_label_cai(box))
      continue;
    dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.z, box.w), k_col_halo, 2.0f);
    dl->AddText(pos, ink, text.c_str());
  }
}

std::vector<mx::db::navaid_row> navaid_layer_cai::run_ils_fetch_cai(const std::filesystem::path& db_file, world_map_view_cai::view_box box)
{
  mx::db::xp_queries_cai queries;
  if (!queries.open_reader_cai(db_file))
    return {};
  const auto started = std::chrono::steady_clock::now();
  auto       rows    = queries.ils_in_box_cai(box.min_lat, box.max_lat, box.min_lon, box.max_lon);
  LOG_TRACE(database, "ILS / LOC: {} read in {} ms", rows.size(),
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  return rows;
}

navaid_layer_cai::fetch_result navaid_layer_cai::run_fetch_cai(const std::filesystem::path& db_file, world_map_view_cai::view_box box)
{
  fetch_result           out;
  mx::db::xp_queries_cai queries;
  out.box = box;
  if (!queries.open_reader_cai(db_file))
    return out;
  const auto started = std::chrono::steady_clock::now();
  out.rows           = queries.navaids_in_box_cai(box.min_lat, box.max_lat, box.min_lon, box.max_lon);
  LOG_TRACE(database, "navaids: {} read in {} ms", out.rows.size(),
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  return out;
}

void navaid_layer_cai::take_fetch_cai()
{
  if (!m_pending.valid() || m_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  auto result = m_pending.get();
  m_rows      = std::move(result.rows);
  m_drawn_rows.clear();
}

// read the view's box (larger) when it is not covered yet (the navaids and the ILS lines)
void navaid_layer_cai::ensure_read_cai(const world_map_view_cai& view)
{
  if (m_test_rows)
    return;
  {
    take_fetch_cai();
    const auto box    = view.view_box_cai();
    const bool inside = m_fetched && box.min_lat >= m_fetched->min_lat && box.max_lat <= m_fetched->max_lat
                        && box.min_lon >= m_fetched->min_lon && box.max_lon <= m_fetched->max_lon;
    if (!inside && !m_pending.valid() && !m_busy && !m_db_file.empty())
    {
      const double width  = box.max_lon - box.min_lon;
      const double height = box.max_lat - box.min_lat;
      world_map_view_cai::view_box padded;
      padded.min_lat = std::max(-90.0, box.min_lat - height * k_navaid_fetch_pad);
      padded.max_lat = std::min(90.0, box.max_lat + height * k_navaid_fetch_pad);
      padded.min_lon = box.min_lon - width * k_navaid_fetch_pad;
      padded.max_lon = box.max_lon + width * k_navaid_fetch_pad;
      m_fetched      = padded;
      world_map_view_cai::view_box ask = padded;
      if (padded.max_lon - padded.min_lon >= 360.0)
      {
        ask.min_lon = -180.0;
        ask.max_lon = 180.0;
      }
      else
      {
        ask.min_lon = wrap_lon_cai(padded.min_lon);   // min > max: across the date line
        ask.max_lon = wrap_lon_cai(padded.max_lon);
      }
      m_pending = std::async(std::launch::async, &navaid_layer_cai::run_fetch_cai, m_db_file, ask);
    }
  }
}

void navaid_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, int detail_shift, const std::function<bool(const std::string&)>& labelled_elsewhere)
{
  m_drawn = 0;
  m_labelled = 0;
  m_drawn_rows.clear();
  const float ppd = view.state_cai().ppd * detail_factor_cai(detail_shift);
  m_last_ppd      = ppd;
  if (ppd < k_navaid_vor_ppd)
    return;
  ensure_read_cai(view);
  const ImVec2 origin = view.origin_cai();
  const ImVec2 size   = view.size_cai();
  const bool   labels = view.show_labels && ppd >= k_navaid_ident_ppd;
  const bool   full   = ppd >= k_navaid_full_ppd;
  for (std::size_t index = 0; index < m_rows.size(); ++index)
  {
    const auto& row = m_rows[index];
    if (row.code != 3 && ppd < k_navaid_all_ppd)
      continue;   // zoomed out: VORs only
    const ImVec2 at = view.to_screen_cai(row.lat, row.lon);
    if (at.x < origin.x - 20.0f || at.y < origin.y - 20.0f || at.x > origin.x + size.x + 20.0f || at.y > origin.y + size.y + 20.0f)
      continue;
    draw_symbol_cai(dl, at, row);
    m_drawn_rows.push_back(index);
    ++m_drawn;
    if (!labels || (labelled_elsewhere && labelled_elsewhere(row.ident)))
      continue;
    const std::string text = full ? fmt::format("{} {} {}", row.ident, row.name, freq_text_cai(row)) : row.ident;
    const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
    const ImVec2      pos(at.x + k_navaid_symbol_px + 4.0f, at.y + 2.0f);
    const ImVec4      box(pos.x - 2.0f, pos.y, pos.x + ts.x + 2.0f, pos.y + ts.y);
    if (!view.claim_label_cai(box))
      continue;
    dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.z, box.w), k_col_halo, 2.0f);
    dl->AddText(pos, row.code == 2 ? k_col_ndb : k_col_vor, text.c_str());
    ++m_labelled;
  }
}

mx::nav::resolved_fix navaid_layer_cai::as_fix_cai(const mx::db::navaid_row& row)
{
  mx::nav::resolved_fix fix;
  fix.ident    = row.ident;
  fix.region   = row.region;
  fix.kind     = row.code == 2 ? mx::nav::fix_kind::ndb : (row.code == 3 ? mx::nav::fix_kind::vor : mx::nav::fix_kind::dme);
  fix.found    = true;
  fix.lat      = row.lat;
  fix.lon      = row.lon;
  fix.freq_mhz = row.freq_value_cai();
  fix.type     = row.type;
  fix.name     = row.name;
  return fix;
}

std::optional<mx::nav::resolved_fix> navaid_layer_cai::hit_cai(const world_map_view_cai& view, ImVec2 screen) const
{
  std::optional<mx::nav::resolved_fix> best;
  float                                best_distance = k_navaid_hit_px;
  for (const std::size_t index : m_drawn_rows)
  {
    if (index >= m_rows.size())
      continue;
    const ImVec2 at       = view.to_screen_cai(m_rows[index].lat, m_rows[index].lon);
    const float  distance = std::hypot(at.x - screen.x, at.y - screen.y);
    if (distance < best_distance)
    {
      best_distance = distance;
      best          = as_fix_cai(m_rows[index]);
    }
  }
  return best;
}

} // namespace mx::ui
