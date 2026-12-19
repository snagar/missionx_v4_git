// ui/common/airport_layer.cpp
//
// Role:
//   The airports on the world map (see airport_layer.hpp).

#include "ui/common/airport_layer.hpp"

#include <algorithm>
#include <cmath>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

const ImU32 k_col_ils        = IM_COL32(20, 60, 160, 255);    // chart blue: the airport has an ILS / LOC
const ImU32 k_col_no_ils     = IM_COL32(170, 30, 140, 255);   // chart magenta
const ImU32 k_col_strip      = IM_COL32(170, 30, 140, 170);   // grass / dirt strips: lighter
const ImU32 k_col_halo       = IM_COL32(255, 255, 255, 200);  // under the symbols and labels
const ImU32 k_col_label      = IM_COL32(20, 20, 40, 255);
const ImU32 k_col_hover      = IM_COL32(255, 140, 0, 255);
const ImU32 k_col_mark       = IM_COL32(255, 214, 0, 255);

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

bool rect_overlap_cai(const ImVec4& a, const ImVec4& b)
{
  return a.x < b.z && b.x < a.z && a.y < b.w && b.y < a.w;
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
    if (m_open)
      m_q.close_cai();
    m_open        = false;
    m_open_failed = false;
    m_rows.clear();
    m_fetched_rank = -1;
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

void airport_layer_cai::fetch_cai(const world_map_view_cai::view_box& box, int min_rank)
{
  // the box read: 50% larger on each side, so a small pan does not read again
  const double w = box.max_lon - box.min_lon;
  const double h = box.max_lat - box.min_lat;
  world_map_view_cai::view_box f;
  f.min_lat = std::max(-90.0, box.min_lat - h * k_airport_fetch_pad);
  f.max_lat = std::min(90.0, box.max_lat + h * k_airport_fetch_pad);
  f.min_lon = box.min_lon - w * k_airport_fetch_pad;
  f.max_lon = box.max_lon + w * k_airport_fetch_pad;

  double min_lon = -180.0;
  double max_lon = 180.0;
  if (f.max_lon - f.min_lon < 360.0)
  {
    min_lon = wrap_cai(f.min_lon);   // min > max: the box crosses the date line
    max_lon = wrap_cai(f.max_lon);
  }
  m_rows         = m_q.airports_in_box_cai(f.min_lat, f.max_lat, min_lon, max_lon, min_rank);
  m_fetched      = f;
  m_fetched_rank = min_rank;
}

void airport_layer_cai::mark_cai(const mx::db::airport_row& row)
{
  m_marked    = row;
  m_marked_at = ImGui::GetTime();
}

std::vector<mx::db::airport_row> airport_layer_cai::search_cai(const std::string& text)
{
  if (!ready_cai())
    return {};
  return m_q.airports_search_cai(text);
}

void airport_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const airport_layer_options& opt)
{
  m_drawn   = 0;
  m_limited = false;
  m_hovered.reset();
  if (!ready_cai())
    return;

  // step 1: read the box when the view left the last one, or other ranks are needed
  const float ppd      = view.state_cai().ppd;
  const int   min_rank = min_rank_for_ppd_cai(ppd);
  const auto  box      = view.view_box_cai();
  const bool  inside   = (m_fetched.max_lon - m_fetched.min_lon >= 360.0 || (box.min_lon >= m_fetched.min_lon && box.max_lon <= m_fetched.max_lon)) &&
                      box.min_lat >= m_fetched.min_lat && box.max_lat <= m_fetched.max_lat;
  if (min_rank != m_fetched_rank || !inside)
    fetch_cai(box, min_rank);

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
  ImFont*     font      = ImGui::GetFont();
  const float icon_size = ImGui::GetFontSize() * 0.8f;

  for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it)
  {
    const auto& a = *it;
    if (a.rank == 1 && !opt.show_strips)
      continue;
    if (a.rank == 0 && !opt.show_heliports)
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
  if (opt.show_labels)
  {
    std::vector<ImVec4> taken;
    taken.reserve(k_airport_max_labels);
    for (auto it = shown.rbegin(); it != shown.rend() && static_cast<int>(taken.size()) < k_airport_max_labels; ++it)
    {
      const auto& a = *it->row;
      if (a.icao.empty() || ppd < k_airport_label_ppd[static_cast<std::size_t>(std::clamp(a.rank, 0, 5))])
        continue;
      const ImVec2 ts = ImGui::CalcTextSize(a.icao.c_str());
      const ImVec2 at(it->at.x + it->radius + 3.0f, it->at.y - ts.y * 0.5f);
      const ImVec4 r(at.x - 1.0f, at.y, at.x + ts.x + 1.0f, at.y + ts.y);
      if (std::any_of(taken.begin(), taken.end(), [&](const ImVec4& t) { return rect_overlap_cai(t, r); }))
        continue;
      if (dl->VtxBuffer.Size - vtx_from > k_airport_vertex_budget)
      {
        m_limited = true;
        break;
      }
      taken.push_back(r);
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.z, r.w), k_col_halo, 2.0f);
      dl->AddText(at, k_col_label, a.icao.c_str());
    }
  }

  // step 4: the found airport pulses for a few seconds
  const double since = ImGui::GetTime() - m_marked_at;
  if (m_marked && since < static_cast<double>(k_airport_focus_mark_s))
  {
    const ImVec2 p = view.to_screen_cai(m_marked->lat, m_marked->lon);
    const float  t = static_cast<float>(std::fmod(since, 1.0));
    dl->AddCircle(p, 8.0f + t * 18.0f, k_col_mark, 24, 3.0f * (1.0f - t) + 1.0f);
  }

  // step 5: the airport under the mouse
  if (best != nullptr)
  {
    m_hovered = *best;
    dl->AddCircle(best_at, 11.0f, k_col_hover, 16, 2.0f);
    ui_tooltip_cai(tooltip_text_cai(*best).c_str());
  }
}

} // namespace mx::ui
