// =====================================================================================
// ui/common/procedure_layer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Procedures on the map (see procedure_layer.hpp).
// =====================================================================================

#include "ui/common/procedure_layer.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"
#include "ui/common/colors.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

namespace nav = mx::nav;

namespace
{

const ImU32 k_col_ink  = color::u32_cai(color::mx_proc_ink);
const ImU32 k_col_halo = color::u32_cai(color::white, 0.85f);

bool is_one_of_cai(char c, const char* set)
{
  for (const char* s = set; *s != '\0'; ++s)
    if (*s == c)
      return true;
  return false;
}

// every transition's path; a part that follows another starts where that one ends
std::vector<nav::proc_path> build_paths_cai(const nav::airport_procedures& ap, const nav::procedure& p, double var)
{
  std::vector<nav::proc_path> out(p.transitions.size());
  if (p.kind == nav::proc_kind::approach)
  {
    for (std::size_t i = 0; i < p.transitions.size(); ++i)
      out[i] = nav::build_transition_path_cai(ap, p, p.transitions[i], var);
    return out;
  }
  const bool  sid        = p.kind == nav::proc_kind::sid;
  const char* first      = sid ? "14FT" : "147F";   // SID runway / STAR en-route parts: start on their own
  const char* common     = sid ? "25M" : "258M";
  std::optional<std::size_t> first_done;
  std::optional<std::size_t> common_done;
  for (std::size_t i = 0; i < p.transitions.size(); ++i)
    if (is_one_of_cai(p.transitions[i].route_type, first))
    {
      out[i] = nav::build_transition_path_cai(ap, p, p.transitions[i], var);
      if (!first_done)
        first_done = i;
    }
  for (std::size_t i = 0; i < p.transitions.size(); ++i)
    if (is_one_of_cai(p.transitions[i].route_type, common))
    {
      std::optional<nav::geo_point> start;
      std::optional<double>         trk;
      if (first_done)
      {
        start = out[*first_done].end;
        trk   = out[*first_done].end_track_deg;
      }
      out[i] = nav::build_transition_path_cai(ap, p, p.transitions[i], var, start, trk);
      if (!common_done)
        common_done = i;
    }
  for (std::size_t i = 0; i < p.transitions.size(); ++i)
  {
    const char rt = p.transitions[i].route_type;
    if (is_one_of_cai(rt, first) || is_one_of_cai(rt, common))
      continue;
    const auto from = common_done ? common_done : first_done;
    std::optional<nav::geo_point> start;
    std::optional<double>         trk;
    if (from)
    {
      start = out[*from].end;
      trk   = out[*from].end_track_deg;
    }
    out[i] = nav::build_transition_path_cai(ap, p, p.transitions[i], var, start, trk);
  }
  return out;
}

float dist_to_segment_cai(ImVec2 p, ImVec2 a, ImVec2 b)
{
  const float dx = b.x - a.x;
  const float dy = b.y - a.y;
  const float l2 = dx * dx + dy * dy;
  float       t  = l2 > 0.0f ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0.0f;
  t              = std::clamp(t, 0.0f, 1.0f);
  const float x  = a.x + t * dx - p.x;
  const float y  = a.y + t * dy - p.y;
  return std::sqrt(x * x + y * y);
}

void dashed_line_cai(ImDrawList* dl, const std::vector<ImVec2>& pts, ImU32 col, float thickness)
{
  bool  on   = true;
  float left = k_proc_dash_px;
  for (std::size_t i = 1; i < pts.size(); ++i)
  {
    ImVec2      a   = pts[i - 1];
    const ImVec2 b  = pts[i];
    float       len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    while (len > 0.0f)
    {
      const float  step = std::min(left, len);
      const float  t    = step / len;
      const ImVec2 m(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
      if (on)
        dl->AddLine(a, m, col, thickness);
      a = m;
      len -= step;
      left -= step;
      if (left <= 0.0f)
      {
        on   = !on;
        left = k_proc_dash_px;
      }
    }
  }
}

void arrow_head_cai(ImDrawList* dl, ImVec2 from, ImVec2 tip, ImU32 col)
{
  const float dx  = tip.x - from.x;
  const float dy  = tip.y - from.y;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len < 1.0f)
    return;
  const float  ux = dx / len, uy = dy / len;
  const float  s  = 9.0f;
  const ImVec2 b1(tip.x - ux * s - uy * s * 0.5f, tip.y - uy * s + ux * s * 0.5f);
  const ImVec2 b2(tip.x - ux * s + uy * s * 0.5f, tip.y - uy * s - ux * s * 0.5f);
  dl->AddTriangleFilled(tip, b1, b2, col);
}

void label_cai(world_map_view_cai& view, ImDrawList* dl, ImVec2 at, const std::string& text, ImU32 ink)
{
  const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
  const ImVec4 box(at.x - 2.0f, at.y, at.x + ts.x + 2.0f, at.y + ts.y);
  if (!view.claim_label_cai(box))
    return;
  dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.z, box.w), k_col_halo, 2.0f);
  dl->AddText(at, ink, text.c_str());
}

} // namespace

ImU32 procedure_layer_cai::color_cai(nav::proc_kind kind, bool missed, float alpha)
{
  if (missed)
    return color::u32_cai(color::mx_proc_missed, alpha);
  switch (kind)
  {
    case nav::proc_kind::sid: return color::u32_cai(color::mx_proc_sid, alpha);
    case nav::proc_kind::star: return color::u32_cai(color::mx_proc_star, alpha);
    default: return color::u32_cai(color::mx_proc_approach, alpha);
  }
}

std::string procedure_layer_cai::kind_text_cai(nav::proc_kind kind)
{
  switch (kind)
  {
    case nav::proc_kind::sid: return "SID";
    case nav::proc_kind::star: return "STAR";
    default: return "Approach";
  }
}

std::string procedure_layer_cai::procedure_text_cai(const nav::procedure& p)
{
  std::string s = p.ident;
  if (p.kind == nav::proc_kind::approach)
  {
    s += "  " + nav::approach_type_text_cai(p.ident);
    const auto rw = nav::runway_of_approach_cai(p.ident);
    s += rw.empty() ? std::string("  circling") : "  " + rw;
    for (const auto& l : p.rnav_levels)
      s += "  " + l;
    return s;
  }
  const auto rws = p.runways_cai();
  for (std::size_t i = 0; i < rws.size() && i < 4; ++i)
    s += (i == 0 ? "  " : " ") + rws[i];
  if (rws.size() > 4)
    s += " ...";
  return s;
}

void procedure_layer_cai::set_source_cai(const std::filesystem::path& xplane_root, const std::string& source_text)
{
  if (m_service && xplane_root == m_root && source_text == m_source_text)
    return;
  m_root        = xplane_root;
  m_source_text = source_text;
  if (!m_service)
    m_service = std::make_unique<nav::procedures_service_cai>(m_root, nav::nav_source_from_text_cai(source_text));
  else
  {
    m_service->set_root_cai(m_root);
    m_service->set_source_cai(nav::nav_source_from_text_cai(source_text));
  }
  hide_all_cai();
}

bool procedure_layer_cai::ui_source_button_cai(std::string& source_text)
{
  if (!m_service)
    return false;
  const auto& src   = m_service->source_cai();
  const auto  label = fmt::format(ICON_FA_ROUTE " {}{} " ICON_FA_CARET_DOWN, src.source == nav::nav_source::custom ? "Custom" : "X-Plane",
                                  src.cycle.empty() ? std::string{} : " " + src.cycle);
  if (ui_button_cai(label.c_str()))
    ImGui::OpenPopup("##nav_source");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai((std::string("Procedures from: ") + src.label_cai()
                    + (src.fallback ? "\nThe chosen data has no CIFP folder, so this one is used." : "")
                    + (src.available ? "" : "\nNo CIFP folder found: no procedures."))
                     .c_str());
  bool changed = false;
  if (ImGui::BeginPopup("##nav_source"))
  {
    ImGui::TextColored(theme::k_text_dim, "Procedures (approaches, SIDs, STARs) from:");
    for (const auto s : { nav::nav_source::custom, nav::nav_source::xplane })
    {
      const auto info = nav::nav_source_info_cai(m_root, s);
      const auto text = info.label_cai() + (info.available ? "" : "  (not found)");
      if (ImGui::RadioButton(text.c_str(), nav::nav_source_from_text_cai(source_text) == s) && info.available)
      {
        source_text = nav::nav_source_text_cai(s);
        changed     = true;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::TextColored(theme::k_text_dim, "Custom Data is your own (for example Navigraph); X-Plane data comes with X-Plane.");
    ImGui::EndPopup();
  }
  if (changed)
    set_source_cai(m_root, source_text);
  return changed;
}

bool procedure_layer_cai::is_shown_cai(const std::string& icao, nav::proc_kind kind, const std::string& ident) const
{
  return std::any_of(m_shown.begin(), m_shown.end(), [&](const shown& s) { return s.icao == icao && s.kind == kind && s.ident == ident; });
}

void procedure_layer_cai::show_cai(const std::shared_ptr<const nav::airport_procedures>& ap, const nav::procedure& p)
{
  if (!ap || is_shown_cai(ap->icao, p.kind, p.ident))
    return;
  shown s;
  s.icao    = ap->icao;
  s.kind    = p.kind;
  s.ident   = p.ident;
  s.ap      = ap;
  s.mag_var = m_sim != nullptr ? m_sim->magnetic_variation_cai(ap->lat, ap->lon).value_or(nav::k_default_mag_var_deg) : nav::k_default_mag_var_deg;
  s.paths   = build_paths_cai(*ap, p, s.mag_var);
  m_shown.push_back(std::move(s));
}

void procedure_layer_cai::hide_cai(const std::string& icao, nav::proc_kind kind, const std::string& ident)
{
  m_shown.erase(std::remove_if(m_shown.begin(), m_shown.end(), [&](const shown& s) { return s.icao == icao && s.kind == kind && s.ident == ident; }),
                m_shown.end());
  if (m_plate && m_plate->icao == icao && m_plate->kind == kind && m_plate->ident == ident)
    m_plate.reset();
  m_selected.reset();
  m_hover.reset();
}

void procedure_layer_cai::hide_all_cai()
{
  m_shown.clear();
  m_plate.reset();
  m_selected.reset();
  m_hover.reset();
}

void procedure_layer_cai::ui_airport_section_cai(const std::string& icao, double lat, double lon)
{
  if (!m_service)
    return;
  const auto ap = m_service->get_cai(icao, lat, lon);
  ImGui::TextColored(theme::k_text_dim, "%s", m_service->source_cai().label_cai().c_str());
  if (!ap)
  {
    const auto st = m_service->status_cai();
    ImGui::TextColored(theme::k_text_dim, "%s", st.empty() ? "Reading ..." : st.c_str());
    return;
  }
  if (!ap->has_file || ap->cifp.procedures.empty())
  {
    ImGui::TextColored(theme::k_text_dim, "No procedures for %s in this data.", icao.c_str());
    return;
  }
  if (!ap->missing.empty())
  {
    ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " %zu fixes not found (not drawn)", ap->missing.size());
    if (ImGui::IsItemHovered())
    {
      std::string list;
      for (std::size_t i = 0; i < ap->missing.size() && i < 20; ++i)
        list += (i ? ", " : "") + ap->missing[i];
      ui_tooltip_cai(list.c_str());
    }
  }
  bool any_here = false;
  for (const auto& s : m_shown)
    any_here = any_here || s.icao == icao;
  if (any_here && ui_button_cai(ICON_FA_EYE_SLASH " Hide this airport's procedures"))
  {
    for (const auto& p : ap->cifp.procedures)
      hide_cai(icao, p.kind, p.ident);
  }
  for (const auto kind : { nav::proc_kind::approach, nav::proc_kind::sid, nav::proc_kind::star })
  {
    const std::size_t n = ap->count_cai(kind);
    if (n == 0)
      continue;
    // the colour of the kind, as on the map
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color_cai(kind, false)));
    const bool open = ImGui::TreeNodeEx(fmt::format("{}s ({})##{}", kind_text_cai(kind), n, static_cast<int>(kind)).c_str(),
                                        kind == nav::proc_kind::approach ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    ImGui::PopStyleColor();
    if (!open)
      continue;
    std::vector<const nav::procedure*> list;
    for (const auto& p : ap->cifp.procedures)
      if (p.kind == kind)
        list.push_back(&p);
    std::sort(list.begin(), list.end(), [](const nav::procedure* a, const nav::procedure* b) {
      const auto ra = a->kind == nav::proc_kind::approach ? nav::runway_of_approach_cai(a->ident) : std::string{};
      const auto rb = b->kind == nav::proc_kind::approach ? nav::runway_of_approach_cai(b->ident) : std::string{};
      return ra != rb ? ra < rb : a->ident < b->ident;
    });
    for (const auto* p : list)
    {
      bool on = is_shown_cai(icao, p->kind, p->ident);
      // build 52: the plate
      if (ui_icon_button_cai(fmt::format("##plate{}{}", static_cast<int>(p->kind), p->ident).c_str(), ICON_FA_FILE_ALT, theme::k_button))
      {
        show_cai(ap, *p);
        open_plate_cai(icao, p->kind, p->ident, {}, {}, true);
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Open its plate (over the map)");
      ImGui::SameLine();
      if (ImGui::Checkbox(fmt::format("{}##{}{}", procedure_text_cai(*p), static_cast<int>(p->kind), p->ident).c_str(), &on))
      {
        if (on)
          show_cai(ap, *p);
        else
          hide_cai(icao, p->kind, p->ident);
      }
      if (ImGui::IsItemHovered())
      {
        std::string t = kind_text_cai(p->kind) + " " + p->ident + ", transitions:";
        for (const auto& tr : p->transitions)
          t += " " + (tr.name.empty() ? std::string("(final)") : tr.name);
        ui_tooltip_cai(t.c_str());
      }
    }
    ImGui::TreePop();
  }
}

std::optional<procedure_layer_cai::hit> procedure_layer_cai::hit_test_cai(const world_map_view_cai& view, ImVec2 screen) const
{
  std::optional<hit> best;
  float              best_d = k_proc_hover_px;
  for (std::size_t si = 0; si < m_shown.size(); ++si)
    for (std::size_t pi = 0; pi < m_shown[si].paths.size(); ++pi)
    {
      const auto& segs = m_shown[si].paths[pi].segments;
      for (std::size_t gi = 0; gi < segs.size(); ++gi)
      {
        const auto& pts = segs[gi].points;
        for (std::size_t k = 1; k < pts.size(); ++k)
        {
          const float d = dist_to_segment_cai(screen, view.to_screen_cai(pts[k - 1].lat, pts[k - 1].lon), view.to_screen_cai(pts[k].lat, pts[k].lon));
          if (d < best_d)
          {
            best_d = d;
            best   = hit{ si, pi, gi };
          }
        }
      }
    }
  return best;
}

std::string procedure_layer_cai::hit_text_cai(const hit& h) const
{
  const auto& s   = m_shown[h.shown_index];
  const auto& seg = s.paths[h.path_index].segments[h.segment_index];
  const auto& leg = seg.transition->legs[seg.leg_index];
  std::string t   = fmt::format("{} {} {}", s.icao, kind_text_cai(s.kind), s.ident);
  if (!seg.transition->name.empty())
    t += "  transition " + seg.transition->name;
  if (seg.missed)
    t += "  (missed approach)";
  t += "\n" + leg.path_term + (leg.fix.empty() ? std::string{} : " " + leg.fix.ident);
  if (leg.course_deg)
    t += fmt::format("  {:03.0f}{}", *leg.course_deg, leg.course_true ? " true" : "");
  if (leg.distance_nm)
    t += fmt::format("  {:.1f} nm", *leg.distance_nm);
  if (const auto a = nav::altitude_text_cai(leg); !a.empty())
    t += "  " + a + " ft";
  if (const auto sp = nav::speed_text_cai(leg); !sp.empty())
    t += "  " + sp + " kt";
  if (seg.open)
    t += "\nOpen: it ends where the plane reaches its altitude / is turned (drawn " + fmt::format("{:.0f}", nav::k_open_leg_nm) + " nm)";
  t += "\nClick: open its plate";
  return t;
}

void procedure_layer_cai::draw_fixes_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const
{
  const float ppd = view.state_cai().ppd;
  // each fix once; its first altitude / speed limit
  struct fix_draw
  {
    const nav::resolved_fix* f{ nullptr };
    std::string              limits;
  };
  std::map<std::string, fix_draw> fixes;
  const nav::procedure*           p = s.ap->cifp.find_cai(s.kind, s.ident);
  if (p == nullptr)
    return;
  for (const auto& t : p->transitions)
    for (const auto& l : t.legs)
    {
      if (l.fix.empty() || (l.fix.section == 'P' && l.fix.subsection == 'G'))
        continue;
      const auto* f = s.ap->fix_cai(l.fix);
      if (f == nullptr || !f->found)
        continue;
      auto& d = fixes[nav::fix_key_cai(l.fix)];
      d.f     = f;
      if (d.limits.empty())
      {
        auto a  = nav::altitude_text_cai(l);
        auto sp = nav::speed_text_cai(l);
        d.limits = a + (sp.empty() ? "" : (a.empty() ? "" : " ") + sp + "kt");
      }
    }
  for (const auto* n : s.ap->navaids_of_cai(*p))
  {
    auto& d = fixes["nav|" + n->ident + "|" + n->region];
    d.f     = n;
  }
  for (const auto& [key, d] : fixes)
  {
    const ImVec2 c = view.to_screen_cai(d.f->lat, d.f->lon);
    if (c.x < view.origin_cai().x - 50.0f || c.y < view.origin_cai().y - 50.0f || c.x > view.origin_cai().x + view.size_cai().x + 50.0f
        || c.y > view.origin_cai().y + view.size_cai().y + 50.0f)
      continue;
    const float r = 5.0f;
    switch (d.f->kind)
    {
      case nav::fix_kind::vor:
      case nav::fix_kind::dme:
      {
        ImVec2 hex[6];
        for (int i = 0; i < 6; ++i)
          hex[i] = ImVec2(c.x + 7.0f * std::cos(static_cast<float>(i) * 1.0472f), c.y + 7.0f * std::sin(static_cast<float>(i) * 1.0472f));
        dl->AddConvexPolyFilled(hex, 6, k_col_halo);
        dl->AddPolyline(hex, 6, k_col_ink, ImDrawFlags_Closed, 1.5f);
        dl->AddCircleFilled(c, 1.5f, k_col_ink);
        break;
      }
      case nav::fix_kind::ndb:
        dl->AddCircleFilled(c, 7.0f, k_col_halo);
        dl->AddCircle(c, 7.0f, k_col_ink, 12, 1.0f);
        dl->AddCircle(c, 4.0f, k_col_ink, 10, 1.0f);
        break;
      case nav::fix_kind::localizer:
        dl->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y), k_col_ink);
        break;
      default:
        dl->AddTriangleFilled(ImVec2(c.x, c.y - r - 1.0f), ImVec2(c.x + r, c.y + r - 1.0f), ImVec2(c.x - r, c.y + r - 1.0f), k_col_halo);
        dl->AddTriangle(ImVec2(c.x, c.y - r - 1.0f), ImVec2(c.x + r, c.y + r - 1.0f), ImVec2(c.x - r, c.y + r - 1.0f), k_col_ink, 1.5f);
        break;
    }
    if (ppd < k_proc_label_ppd || !view.show_labels)
      continue;
    std::string text = d.f->ident;
    const bool  is_nav = d.f->kind == nav::fix_kind::vor || d.f->kind == nav::fix_kind::dme || d.f->kind == nav::fix_kind::ndb
                     || d.f->kind == nav::fix_kind::localizer;
    if (is_nav && d.f->freq_mhz > 0.0)
      text += d.f->kind == nav::fix_kind::ndb ? fmt::format(" {:.0f}", d.f->freq_mhz) : fmt::format(" {:.2f}", d.f->freq_mhz);
    if (ppd >= k_proc_limits_ppd && !d.limits.empty())
      text += "  " + d.limits;
    label_cai(view, dl, ImVec2(c.x + 9.0f, c.y - 6.0f), text, k_col_ink);
  }
}

void procedure_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered)
{
  if (m_shown.empty())
    return;
  m_hover.reset();
  if (hovered)
    m_hover = hit_test_cai(view, ImGui::GetIO().MousePos);
  // build 53: the plate's sheet, under the procedure lines (it moves and zooms with the map)
  if (const auto* ps = plate_shown_cai(); ps != nullptr && map_mode_cai() && !m_plate_path_key.empty())
  {
    const ImVec2 nw = view.to_screen_cai(m_sheet_max.lat, m_sheet_min.lon);
    const ImVec2 se = view.to_screen_cai(m_sheet_min.lat, m_sheet_max.lon);
    const paper  pp = paper_cai();
    dl->AddRectFilled(nw, se, ImGui::ColorConvertFloat4ToU32(ImVec4(pp.bg.x, pp.bg.y, pp.bg.z, opacity_cai())));
    dl->AddRect(nw, se, ImGui::ColorConvertFloat4ToU32(ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.6f)), 0.0f, 0, 1.5f);
  }
  std::vector<ImVec2> pts;
  for (std::size_t si = 0; si < m_shown.size(); ++si)
  {
    const auto& s = m_shown[si];
    for (std::size_t pi = 0; pi < s.paths.size(); ++pi)
      for (std::size_t gi = 0; gi < s.paths[pi].segments.size(); ++gi)
      {
        const auto& seg = s.paths[pi].segments[gi];
        if (seg.points.size() < 2)
          continue;
        pts.clear();
        for (const auto& g : seg.points)
          pts.push_back(view.to_screen_cai(g.lat, g.lon));
        const bool  lit  = (m_hover && m_hover->shown_index == si && m_hover->path_index == pi)
                         || (m_selected && m_selected->shown_index == si && m_selected->path_index == pi);
        const float band = lit ? k_proc_band_px * 1.4f : k_proc_band_px;
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), color_cai(s.kind, seg.missed, lit ? 0.55f : k_proc_band_alpha), ImDrawFlags_None, band);
        const ImU32 line = color_cai(s.kind, seg.missed);
        if (seg.open)
        {
          dashed_line_cai(dl, pts, line, k_proc_line_px);
          arrow_head_cai(dl, pts[pts.size() - 2], pts.back(), line);
        }
        else
          dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), line, ImDrawFlags_None, k_proc_line_px);
      }
    draw_fixes_cai(view, dl, s);
  }
  if (m_hover)
    ui_tooltip_cai(hit_text_cai(*m_hover).c_str());
}

bool procedure_layer_cai::click_cai(world_map_view_cai& view, ImVec2 screen)
{
  const auto h = hit_test_cai(view, screen);
  if (!h)
    return false;
  m_selected = h;
  // build 52: open its plate, with the transition that was clicked
  const auto& s  = m_shown[h->shown_index];
  const auto& tr = *s.paths[h->path_index].segments[h->segment_index].transition;
  std::string runway, enroute;
  if (s.kind == nav::proc_kind::approach)
    enroute = tr.route_type == 'A' ? tr.name : std::string{};
  else if (is_one_of_cai(tr.route_type, s.kind == nav::proc_kind::sid ? "14FT" : "369S"))
    runway = tr.name;
  else if (!is_one_of_cai(tr.route_type, s.kind == nav::proc_kind::sid ? "25M" : "258M"))
    enroute = tr.name;
  open_plate_cai(s.icao, s.kind, s.ident, runway, enroute);
  return true;
}

// ---- build 52: the plate ------------------------------------------------------------

namespace
{


// the transitions of a kind of part (for the choice combos)
std::vector<std::string> part_names_cai(const nav::procedure& p, const char* types)
{
  std::vector<std::string> out;
  for (const auto& t : p.transitions)
    if (is_one_of_cai(t.route_type, types) && !t.name.empty() && std::find(out.begin(), out.end(), t.name) == out.end())
      out.push_back(t.name);
  return out;
}

// a combo of names ("" = the "none" choice when none_text is set)
bool combo_cai(const char* label, std::string& value, const std::vector<std::string>& names, const char* none_text)
{
  bool        changed = false;
  const char* shown   = value.empty() ? (none_text != nullptr ? none_text : "") : value.c_str();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
  if (ImGui::BeginCombo(label, shown))
  {
    if (none_text != nullptr && ImGui::Selectable(none_text, value.empty()))
    {
      value   = {};
      changed = true;
    }
    for (const auto& n : names)
      if (ImGui::Selectable(n.c_str(), n == value))
      {
        value   = n;
        changed = true;
      }
    ImGui::EndCombo();
  }
  return changed;
}

// 1, 2, 5, 10, 20 ... nm: the largest that fits in "max_nm"
double nice_nm_cai(double max_nm)
{
  double best = 0.5;
  for (const double v : { 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0 })
    if (v <= max_nm)
      best = v;
  return best;
}

} // namespace

void procedure_layer_cai::open_plate_cai(const std::string& icao, nav::proc_kind kind, const std::string& ident, const std::string& runway,
                                         const std::string& enroute, bool fit)
{
  m_plate = plate{ icao, kind, ident, runway, enroute };
  m_plate_path_key.clear();
  m_fit_sheet = fit;
}

const procedure_layer_cai::shown* procedure_layer_cai::plate_shown_cai() const
{
  if (!m_plate)
    return nullptr;
  for (const auto& s : m_shown)
    if (s.icao == m_plate->icao && s.kind == m_plate->kind && s.ident == m_plate->ident)
      return &s;
  return nullptr;
}

// build 53: white, pale yellow (easy on the eyes for text), black
procedure_layer_cai::paper procedure_layer_cai::paper_cai() const
{
  const std::string p = m_settings != nullptr ? m_settings->plate_paper : std::string("white");
  if (p == "black")
    return { ImVec4(0.07f, 0.07f, 0.09f, 1.0f), ImVec4(0.93f, 0.93f, 0.95f, 1.0f), ImVec4(0.70f, 0.72f, 0.78f, 1.0f), ImVec4(1.0f, 0.78f, 0.30f, 1.0f) };
  if (p == "yellow")
    return { ImVec4(1.00f, 0.98f, 0.82f, 1.0f), color::mx_proc_ink, ImVec4(0.30f, 0.29f, 0.22f, 1.0f), theme::k_warn_text };
  return { ImVec4(1.0f, 1.0f, 1.0f, 1.0f), color::mx_proc_ink, theme::k_text_dim, theme::k_warn_text };
}

float procedure_layer_cai::opacity_cai() const
{
  const float a = m_settings != nullptr ? m_settings->plate_opacity : k_plate_default_alpha;
  return std::clamp(a, k_plate_min_alpha, 1.0f);
}

bool procedure_layer_cai::map_mode_cai() const
{
  return m_settings == nullptr || m_settings->plate_mode != "window";
}

void procedure_layer_cai::update_plate_path_cai(const shown& s, const nav::procedure& p)
{
  const std::string key = m_plate->runway + "|" + m_plate->enroute;
  if (key == m_plate_path_key)
    return;
  m_plate_path     = nav::build_route_path_cai(*s.ap, p, m_plate->runway, m_plate->enroute, s.mag_var);
  m_plate_profile  = nav::build_profile_cai(*s.ap, p, m_plate_path);
  m_plate_path_key = key;
  // the sheet: the route (missed approach too) and the runway, with room around
  double min_lat = 90, max_lat = -90, min_lon = 180, max_lon = -180;
  auto   lmbda_add = [&](double lat, double lon) {
    min_lat = std::min(min_lat, lat);
    max_lat = std::max(max_lat, lat);
    min_lon = std::min(min_lon, lon);
    max_lon = std::max(max_lon, lon);
  };
  for (const auto& seg : m_plate_path.segments)
    for (const auto& g : seg.points)
      lmbda_add(g.lat, g.lon);
  for (const auto& rw : p.runways_cai())
    if (const auto* t = s.ap->cifp.runway_cai(rw))
      lmbda_add(t->lat, t->lon);
  if (min_lat > max_lat)
    lmbda_add(s.ap->lat, s.ap->lon);
  const double kx     = std::max(0.1, std::cos((min_lat + max_lat) * 0.5 * 3.14159265358979323846 / 180.0));
  const double min_d  = k_plate_sheet_min_nm / 60.0;
  const double m_lat  = std::max((max_lat - min_lat) * k_plate_sheet_margin, min_d);
  const double m_lon  = std::max((max_lon - min_lon) * k_plate_sheet_margin, min_d / kx);
  m_sheet_min         = { min_lat - m_lat, min_lon - m_lon };
  m_sheet_max         = { max_lat + m_lat, max_lon + m_lon };
}

float procedure_layer_cai::window_inset_cai(const world_map_view_cai& view) const
{
  if (!m_plate || map_mode_cai())
    return 0.0f;
  return std::min(ImGui::GetFontSize() * k_plate_width_em, view.size_cai().x * 0.6f) + 12.0f;
}

void procedure_layer_cai::fit_sheet_cai(world_map_view_cai& view) const
{
  const ImVec2 sz    = view.size_cai();
  const double kx    = std::max(0.1, std::cos((m_sheet_min.lat + m_sheet_max.lat) * 0.5 * 3.14159265358979323846 / 180.0));
  const double ppd_y = sz.y * 0.85 / std::max(1e-4, m_sheet_max.lat - m_sheet_min.lat);
  const double ppd_x = view.visible_width_cai() * 0.85 / std::max(1e-4, (m_sheet_max.lon - m_sheet_min.lon) * kx);   // build 54
  view.center_on_cai((m_sheet_min.lat + m_sheet_max.lat) * 0.5, (m_sheet_min.lon + m_sheet_max.lon) * 0.5, static_cast<float>(std::min(ppd_x, ppd_y)));
}

void procedure_layer_cai::ui_plate_cai(world_map_view_cai& view)
{
  const shown* s = plate_shown_cai();
  if (s == nullptr)
  {
    m_plate.reset();
    return;
  }
  const nav::procedure* p = s->ap->cifp.find_cai(s->kind, s->ident);
  if (p == nullptr)
    return;
  update_plate_path_cai(*s, *p);
  if (m_fit_sheet && map_mode_cai())
  {
    fit_sheet_cai(view);
    if (view.on_user_moved)
      view.on_user_moved();   // stop following the plane
  }
  m_fit_sheet = false;
  const paper pp = paper_cai();
  ImGui::PushStyleColor(ImGuiCol_Text, pp.ink);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
  if (map_mode_cai())
    ui_plate_sheet_cai(view, *s, *p);
  else
    ui_plate_window_cai(view, *s, *p);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

// the build 52 plate: a panel on the left of the map
void procedure_layer_cai::ui_plate_window_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  const paper  pp = paper_cai();
  const ImVec2 o  = view.origin_cai();
  const ImVec2 sz = view.size_cai();
  const float  w  = std::min(ImGui::GetFontSize() * k_plate_width_em, sz.x * 0.6f);
  ImGui::SetCursorScreenPos(ImVec2(o.x + 6.0f, o.y + 6.0f));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(pp.bg.x, pp.bg.y, pp.bg.z, opacity_cai()));
  if (ImGui::BeginChild("##plate", ImVec2(w, sz.y - 12.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_None))
  {
    ui_plate_title_cai(view, s, p);
    if (m_plate)
    {
      ui_plate_choices_cai(s, p);
      ui_plate_facts_cai(s, p);
      ui_plate_plan_cai(s, p);
      ui_plate_profile_cai(p, ImGui::GetFontSize() * k_plate_profile_height_em);
      ui_plate_legs_cai(s, p);
      ui_plate_info_cai(s, p);
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

// build 53: the plate as a sheet on the map: the title block on its top edge, the profile on
// its bottom edge (both kept inside the map area); the map is the plan view
void procedure_layer_cai::ui_plate_sheet_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  const paper  pp  = paper_cai();
  const ImVec2 o   = view.origin_cai();
  const ImVec2 sz  = view.size_cai();
  const float  fs  = ImGui::GetFontSize();
  const ImVec2 nw  = view.to_screen_cai(m_sheet_max.lat, m_sheet_min.lon);
  const ImVec2 se  = view.to_screen_cai(m_sheet_min.lat, m_sheet_max.lon);
  const float  sw  = se.x - nw.x;
  const float  sh  = se.y - nw.y;
  const bool   big = sh >= fs * k_plate_sheet_small_em;
  const float  w   = std::clamp(sw, fs * k_plate_block_min_em, std::min(fs * k_plate_block_max_em, sz.x - 12.0f));
  // a block's place: on the sheet's edge, but inside the map area
  auto lmbda_clamp = [&](ImVec2 at, ImVec2 size) {
    at.x = std::clamp(at.x, o.x + 6.0f, std::max(o.x + 6.0f, o.x + sz.x - size.x - 6.0f));
    at.y = std::clamp(at.y, o.y + 6.0f, std::max(o.y + 6.0f, o.y + sz.y - size.y - 6.0f));
    return at;
  };
  const ImVec4 bg(pp.bg.x, pp.bg.y, pp.bg.z, std::max(opacity_cai(), 0.85f));   // blocks: text stays readable
  ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
  // top: title, choices, facts, legs (folded), navaids and MSA
  const float top_h = big ? std::min(sz.y * 0.45f, fs * 16.0f) : ImGui::GetFrameHeightWithSpacing() * 1.6f;
  ImGui::SetCursorScreenPos(lmbda_clamp(nw, ImVec2(w, top_h)));
  if (ImGui::BeginChild("##plate_top", ImVec2(w, top_h), ImGuiChildFlags_Borders, ImGuiWindowFlags_None))
  {
    ui_plate_title_cai(view, s, p);
    if (m_plate && big)
    {
      ui_plate_choices_cai(s, p);
      ui_plate_facts_cai(s, p);
      if (ImGui::CollapsingHeader("Legs"))
        ui_plate_legs_cai(s, p);
      ui_plate_info_cai(s, p);
    }
  }
  ImGui::EndChild();
  // bottom: the profile
  if (m_plate && big && !m_plate_profile.points.empty())
  {
    const float  ph = fs * k_plate_profile_height_em + ImGui::GetStyle().WindowPadding.y * 2.0f;
    const ImVec2 at = lmbda_clamp(ImVec2(nw.x, se.y - ph), ImVec2(w, ph));
    ImGui::SetCursorScreenPos(at);
    if (ImGui::BeginChild("##plate_profile", ImVec2(w, ph), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar))
      ui_plate_profile_cai(p, fs * k_plate_profile_height_em);
    ImGui::EndChild();
  }
  ImGui::PopStyleColor();
}

void procedure_layer_cai::ui_plate_title_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  std::string title;
  if (p.kind == nav::proc_kind::approach)
  {
    const auto rw = nav::runway_of_approach_cai(p.ident);
    title = fmt::format("{}  {} {}  ({})", s.icao, nav::approach_type_text_cai(p.ident), rw.empty() ? std::string("circling") : rw, p.ident);
  }
  else
    title = fmt::format("{}  {} {}", s.icao, p.ident, p.kind == nav::proc_kind::sid ? "SID" : "STAR");
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color_cai(p.kind, false)));
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(title.c_str());
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(title.c_str());

  // the tools, on the right: paper, opacity, mode, focus, close
  const float  fh     = ImGui::GetFrameHeight();
  const float  sp     = ImGui::GetStyle().ItemSpacing.x;
  const bool   on_map = map_mode_cai();
  const float  slider = ImGui::GetFontSize() * 4.0f;
  const float  tools  = fh * 0.8f * 3.0f + sp * 3.0f + slider + sp + fh * (on_map ? 3.0f : 2.0f) + sp * (on_map ? 3.0f : 2.0f);
  const float  right  = ImGui::GetContentRegionMax().x;
  if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + tools + sp > right)
    ImGui::NewLine();   // too narrow: the tools on their own line
  else
    ImGui::SameLine(right - tools);
  if (m_settings != nullptr)
  {
    struct swatch
    {
      const char* key;
      ImVec4      col;
      const char* tip;
    };
    const swatch sw[] = { { "white", ImVec4(1, 1, 1, 1), "White paper" },
                          { "yellow", ImVec4(1.0f, 0.98f, 0.82f, 1.0f), "Pale yellow paper (easy on the eyes)" },
                          { "black", ImVec4(0.07f, 0.07f, 0.09f, 1.0f), "Black paper" } };
    for (const auto& x : sw)
    {
      ImGui::PushID(x.key);
      if (ImGui::ColorButton("##paper", x.col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha, ImVec2(fh * 0.8f, fh * 0.8f)))
        m_settings->plate_paper = x.key;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(x.tip);
      if (m_settings->plate_paper == x.key)
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), color::u32_cai(color::mx_copied_yellow), 0.0f, 0, 2.0f);
      ImGui::PopID();
      ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(slider);
    int pct = static_cast<int>(opacity_cai() * 100.0f + 0.5f);
    if (ImGui::SliderInt("##plate_alpha", &pct, static_cast<int>(k_plate_min_alpha * 100.0f), 100, "%d%%"))
      m_settings->plate_opacity = static_cast<float>(pct) / 100.0f;
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("How solid the plate is (the map shows through)");
    ImGui::SameLine();
    if (ui_icon_button_cai("##plate_mode", on_map ? ICON_FA_WINDOW_RESTORE : ICON_FA_MAP, theme::k_button))
    {
      m_settings->plate_mode = on_map ? "window" : "map";
      if (!on_map)
        m_fit_sheet = true;
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(on_map ? "Show the plate as a window (left side)" : "Lay the plate on the map (it moves and zooms with it)");
    ImGui::SameLine();
  }
  if (on_map)
  {
    if (ui_icon_button_cai("##plate_fit", ICON_FA_CROSSHAIRS, theme::k_button))
    {
      fit_sheet_cai(view);
      if (view.on_user_moved)
        view.on_user_moved();
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Zoom the map to the plate");
    ImGui::SameLine();
  }
  if (ui_icon_button_cai("##plate_close", ICON_FA_TIMES, theme::k_button))
    m_plate.reset();
}

void procedure_layer_cai::ui_plate_choices_cai(const shown& s, const nav::procedure& p)
{
  const paper pp = paper_cai();
  ImGui::TextColored(pp.dim, "%s \xC2\xB7 courses magnetic (variation %.1f\xC2\xB0 %s)", s.ap->source.label_cai().c_str(), std::abs(s.mag_var),
                     s.mag_var >= 0.0 ? "E" : "W");
  if (p.kind == nav::proc_kind::approach)
  {
    const auto names = part_names_cai(p, "A");
    if (!names.empty() && combo_cai("Transition##pt", m_plate->enroute, names, "(none)"))
      m_plate_path_key.clear();
  }
  else
  {
    const bool sid = p.kind == nav::proc_kind::sid;
    if (combo_cai("Runway##pr", m_plate->runway, part_names_cai(p, sid ? "14FT" : "369S"), "(first)"))
      m_plate_path_key.clear();
    ImGui::SameLine();
    if (combo_cai("Transition##pe", m_plate->enroute, part_names_cai(p, sid ? "36SV" : "147F"), "(none)"))
      m_plate_path_key.clear();
  }
}

void procedure_layer_cai::ui_plate_facts_cai(const shown& s, const nav::procedure& p)
{
  if (p.kind != nav::proc_kind::approach)
    return;
  std::string facts;
  if (const auto* fin = p.final_cai())
  {
    for (const auto& l : fin->legs)
    {
      const auto* n = l.navaid.empty() ? nullptr : s.ap->fix_cai(l.navaid);
      if (n != nullptr && n->found && n->kind == nav::fix_kind::localizer)
      {
        facts += fmt::format("{} {} {:.2f}", n->type.empty() ? std::string("LOC") : n->type, n->ident, n->freq_mhz);
        if (l.course_deg)
          facts += fmt::format(", course {:03.0f}", *l.course_deg);
        break;
      }
    }
    for (const auto& l : fin->legs)
      if (l.is_faf())
      {
        facts += (facts.empty() ? "" : "  \xC2\xB7  ") + std::string("FAF ") + l.fix.ident;
        if (const auto a = nav::altitude_text_cai(l); !a.empty())
          facts += " " + a + " ft";
        break;
      }
  }
  if (m_plate_profile.glide_deg)
    facts += fmt::format("{}Glide path {:.2f}\xC2\xB0", facts.empty() ? "" : "  \xC2\xB7  ", *m_plate_profile.glide_deg);
  if (m_plate_profile.threshold_ft)
    facts += fmt::format("{}Threshold {} ft", facts.empty() ? "" : "  \xC2\xB7  ", *m_plate_profile.threshold_ft);
  if (!p.rnav_levels.empty())
  {
    facts += facts.empty() ? "RNAV:" : "  \xC2\xB7  RNAV:";
    for (const auto& x : p.rnav_levels)
      facts += " " + x;
  }
  if (!facts.empty())
    ImGui::TextWrapped("%s", facts.c_str());
}

void procedure_layer_cai::ui_plate_plan_cai(const shown& s, const nav::procedure& p)
{
  const paper  pp  = paper_cai();
  const ImU32  ink = ImGui::ColorConvertFloat4ToU32(pp.ink);
  const float  h   = ImGui::GetFontSize() * k_plate_plan_height_em;
  const ImVec2 a   = ImGui::GetCursorScreenPos();
  const ImVec2 sz(ImGui::GetContentRegionAvail().x, h);
  ImGui::Dummy(sz);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), ImGui::ColorConvertFloat4ToU32(ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.4f)), 4.0f);

  // what to fit: the sheet (route + runway + margin)
  const double c_lat  = (m_sheet_min.lat + m_sheet_max.lat) * 0.5;
  const double c_lon  = (m_sheet_min.lon + m_sheet_max.lon) * 0.5;
  const double kx     = std::cos(c_lat * 3.14159265358979323846 / 180.0);
  const double span_x = std::max(1e-4, (m_sheet_max.lon - m_sheet_min.lon) * kx);
  const double span_y = std::max(1e-4, m_sheet_max.lat - m_sheet_min.lat);
  const double scale  = std::min(sz.x / span_x, sz.y / span_y);   // pixels per degree of latitude
  const ImVec2 mid(a.x + sz.x * 0.5f, a.y + sz.y * 0.5f);
  auto lmbda_xy = [&](double lat, double lon) {
    return ImVec2(mid.x + static_cast<float>((lon - c_lon) * kx * scale), mid.y - static_cast<float>((lat - c_lat) * scale));
  };
  dl->PushClipRect(a, ImVec2(a.x + sz.x, a.y + sz.y), true);
  // the runway(s): threshold to the other end
  for (const auto& rw : p.runways_cai())
  {
    const auto* t = s.ap->cifp.runway_cai(rw);
    if (t == nullptr || rw.size() < 4)
      continue;
    int n = (rw[2] - '0') * 10 + (rw[3] - '0') + 18;
    if (n > 36)
      n -= 36;
    std::string other = fmt::format("RW{:02d}", n);
    if (rw.size() > 4)
      other += rw[4] == 'L' ? 'R' : (rw[4] == 'R' ? 'L' : rw[4]);
    if (const auto* e = s.ap->cifp.runway_cai(other))
      dl->AddLine(lmbda_xy(t->lat, t->lon), lmbda_xy(e->lat, e->lon), ink, 4.0f);
  }
  std::vector<ImVec2> pts;
  for (const auto& seg : m_plate_path.segments)
  {
    if (seg.points.size() < 2)
      continue;
    pts.clear();
    for (const auto& g : seg.points)
      pts.push_back(lmbda_xy(g.lat, g.lon));
    const ImU32 col = color_cai(p.kind, seg.missed);
    dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), color_cai(p.kind, seg.missed, 0.3f), ImDrawFlags_None, 6.0f);
    if (seg.open)
    {
      dashed_line_cai(dl, pts, col, 2.0f);
      arrow_head_cai(dl, pts[pts.size() - 2], pts.back(), col);
    }
    else
      dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), col, ImDrawFlags_None, 2.0f);
  }
  std::vector<std::string> done;
  for (const auto& seg : m_plate_path.segments)
  {
    const auto& l = seg.transition->legs[seg.leg_index];
    if (l.fix.empty() || (l.fix.section == 'P' && l.fix.subsection == 'G'))
      continue;
    const auto* f = s.ap->fix_cai(l.fix);
    if (f == nullptr || !f->found)
      continue;
    const auto key = nav::fix_key_cai(l.fix);
    if (std::find(done.begin(), done.end(), key) != done.end())
      continue;
    done.push_back(key);
    const ImVec2 c = lmbda_xy(f->lat, f->lon);
    dl->AddTriangle(ImVec2(c.x, c.y - 5.0f), ImVec2(c.x + 4.5f, c.y + 3.5f), ImVec2(c.x - 4.5f, c.y + 3.5f), ink, 1.5f);
    std::string text = f->ident;
    if (const auto lim = nav::altitude_text_cai(l); !lim.empty())
      text += " " + lim;
    if (l.is_faf())
      text += " FAF";
    if (l.is_map())
      text += " MAP";
    dl->AddText(ImVec2(c.x + 6.0f, c.y - 7.0f), ink, text.c_str());
  }
  dl->AddText(ImVec2(a.x + 6.0f, a.y + 4.0f), ink, ICON_FA_LONG_ARROW_ALT_UP " N");
  const double px_per_nm = scale / 60.0;
  const double bar_nm    = nice_nm_cai(sz.x * 0.3 / px_per_nm);
  const float  bar_px    = static_cast<float>(bar_nm * px_per_nm);
  const ImVec2 b0(a.x + 8.0f, a.y + sz.y - 10.0f);
  dl->AddLine(b0, ImVec2(b0.x + bar_px, b0.y), ink, 2.0f);
  dl->AddLine(ImVec2(b0.x, b0.y - 4.0f), ImVec2(b0.x, b0.y + 1.0f), ink, 2.0f);
  dl->AddLine(ImVec2(b0.x + bar_px, b0.y - 4.0f), ImVec2(b0.x + bar_px, b0.y + 1.0f), ink, 2.0f);
  const std::string bar_text = fmt::format("{:g} nm", bar_nm);
  dl->AddText(ImVec2(b0.x + bar_px + 4.0f, b0.y - ImGui::GetFontSize() * 0.6f), ink, bar_text.c_str());
  // the MSA circle (the first record), top right
  if (!s.ap->msa.empty())
  {
    const auto&  m  = s.ap->msa.front();
    const float  r  = ImGui::GetFontSize() * 2.4f;
    const ImVec2 mc(a.x + sz.x - r - 6.0f, a.y + r + 6.0f);
    dl->AddCircleFilled(mc, r, ImGui::ColorConvertFloat4ToU32(ImVec4(pp.bg.x, pp.bg.y, pp.bg.z, 0.9f)));
    dl->AddCircle(mc, r, ink, 32, 1.5f);
    const double rad = 3.14159265358979323846 / 180.0;
    for (std::size_t i = 0; i < m.sectors.size(); ++i)
    {
      // sector bearings are TO the centre: the boundary goes out on the reciprocal
      const double var    = m.magnetic ? s.mag_var : 0.0;
      const double b_from = m.sectors[i].from_deg + 180.0 + var;
      const double b_to   = (m.sectors.size() > 1 ? m.sectors[(i + 1) % m.sectors.size()].from_deg : m.sectors[i].from_deg + 360.0) + 180.0 + var;
      if (m.sectors.size() > 1)
        dl->AddLine(mc, ImVec2(mc.x + r * static_cast<float>(std::sin(b_from * rad)), mc.y - r * static_cast<float>(std::cos(b_from * rad))), ink,
                    1.0f);
      double mid_b = b_from + std::fmod(std::fmod(b_to - b_from, 360.0) + 360.0, 360.0) * 0.5;
      if (m.sectors.size() == 1)
        mid_b = 180.0;
      const std::string alt = std::to_string(m.sectors[i].alt_ft / 100);
      const ImVec2      ts  = ImGui::CalcTextSize(alt.c_str());
      dl->AddText(ImVec2(mc.x + r * 0.55f * static_cast<float>(std::sin(mid_b * rad)) - ts.x * 0.5f,
                         mc.y - r * 0.55f * static_cast<float>(std::cos(mid_b * rad)) - ts.y * 0.5f),
                  ink, alt.c_str());
    }
    const std::string cap = "MSA " + m.center;
    dl->AddText(ImVec2(mc.x - ImGui::CalcTextSize(cap.c_str()).x * 0.5f, mc.y + r + 1.0f), ink, cap.c_str());
  }
  dl->PopClipRect();
}

// build 53: the side view: fixes by distance, their altitude limits, the glide path, the runway
void procedure_layer_cai::ui_plate_profile_cai(const nav::procedure& p, float height)
{
  const auto&  prof = m_plate_profile;
  const paper  pp   = paper_cai();
  const ImU32  ink  = ImGui::ColorConvertFloat4ToU32(pp.ink);
  const ImU32  dim  = ImGui::ColorConvertFloat4ToU32(pp.dim);
  const ImVec2 a    = ImGui::GetCursorScreenPos();
  const ImVec2 sz(ImGui::GetContentRegionAvail().x, height);
  ImGui::Dummy(sz);
  if (prof.points.empty())
    return;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), ImGui::ColorConvertFloat4ToU32(ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.4f)), 4.0f);
  const float fs     = ImGui::GetFontSize();
  const float left   = a.x + fs * 0.6f;
  const float right  = a.x + sz.x - fs * (prof.has_missed ? 4.0f : 0.8f);
  const float top    = a.y + fs * 1.6f;
  const float bottom = a.y + sz.y - fs * 2.6f;
  double      lo     = prof.threshold_ft ? *prof.threshold_ft : 1e9;
  double      hi     = 0.0;
  for (const auto& pt : prof.points)
    if (pt.alt_ft)
    {
      lo = std::min(lo, *pt.alt_ft);
      hi = std::max(hi, *pt.alt_ft);
    }
  if (hi <= 0.0)
    hi = lo + 1000.0;
  if (lo > hi)
    lo = 0.0;
  lo -= (hi - lo) * 0.08 + 100.0;
  hi += (hi - lo) * 0.10;
  const double total = std::max(0.1, prof.total_nm);
  auto         lmbda_x = [&](double d) { return left + static_cast<float>(d / total) * (right - left); };
  auto         lmbda_y = [&](double alt) { return bottom - static_cast<float>((alt - lo) / (hi - lo)) * (bottom - top); };
  dl->PushClipRect(a, ImVec2(a.x + sz.x, a.y + sz.y), true);
  // the ground at the threshold
  if (prof.threshold_ft)
  {
    const float gy = lmbda_y(*prof.threshold_ft);
    dl->AddRectFilled(ImVec2(left, gy), ImVec2(right, bottom), color::u32_cai(color::mx_runway_soft, 0.35f));
    dl->AddLine(ImVec2(left, gy), ImVec2(right, gy), color::u32_cai(color::mx_runway_soft), 1.5f);
  }
  // the line through the fixes that have an altitude
  const ImU32 col = color_cai(p.kind, false);
  std::optional<ImVec2> last;
  std::optional<ImVec2> faf;
  for (const auto& pt : prof.points)
  {
    const float x = lmbda_x(pt.dist_nm);
    dl->AddLine(ImVec2(x, top - fs * 0.3f), ImVec2(x, bottom), color::u32_cai(color::mx_proc_ink, 0.15f), 1.0f);
    if (pt.alt_ft)
    {
      const ImVec2 q(x, lmbda_y(*pt.alt_ft));
      if (last)
        dl->AddLine(*last, q, col, 2.5f);
      dl->AddCircleFilled(q, 3.0f, col);
      last = q;
      if (pt.faf)
        faf = q;
      if (!pt.alt_text.empty())
        dl->AddText(ImVec2(q.x + 3.0f, q.y - fs * 1.1f), ink, pt.alt_text.c_str());
    }
    // the name under the line, with FAF / MAP
    std::string name = pt.ident + (pt.faf ? " FAF" : "") + (pt.map ? " MAP" : "");
    const float tw   = ImGui::CalcTextSize(name.c_str()).x;
    dl->AddText(ImVec2(std::clamp(x - tw * 0.5f, a.x + 2.0f, a.x + sz.x - tw - 2.0f), bottom + 2.0f), ink, name.c_str());
  }
  // the glide path from the FAF to the threshold
  if (prof.glide_deg && faf && prof.threshold_ft)
  {
    const double tch = static_cast<double>(*prof.threshold_ft + nav::k_default_tch_ft);
    const ImVec2 end(lmbda_x(prof.points.back().dist_nm), lmbda_y(tch));
    dashed_line_cai(dl, { *faf, end }, color::u32_cai(color::mx_proc_approach), 1.5f);
    const std::string gp = fmt::format("GP {:.2f}\xC2\xB0", *prof.glide_deg);
    dl->AddText(ImVec2((faf->x + end.x) * 0.5f, (faf->y + end.y) * 0.5f + 4.0f), ink, gp.c_str());
  }
  // distances between the fixes
  for (std::size_t i = 1; i < prof.points.size(); ++i)
  {
    const double      d    = prof.points[i].dist_nm - prof.points[i - 1].dist_nm;
    const std::string text = fmt::format("{:.1f}", d);
    const float       x    = (lmbda_x(prof.points[i].dist_nm) + lmbda_x(prof.points[i - 1].dist_nm)) * 0.5f;
    dl->AddText(ImVec2(x - ImGui::CalcTextSize(text.c_str()).x * 0.5f, bottom + fs * 1.2f), dim, text.c_str());
  }
  if (prof.has_missed)
  {
    const ImU32 red = color::u32_cai(color::mx_proc_missed);
    const ImVec2 s0(right + fs * 0.4f, bottom - fs * 0.5f);
    const ImVec2 s1(right + fs * 1.6f, top + fs * 0.5f);
    dashed_line_cai(dl, { s0, s1 }, red, 2.0f);
    arrow_head_cai(dl, s0, s1, red);
    dl->AddText(ImVec2(right + fs * 0.2f, a.y + 2.0f), red, "Missed");
  }
  dl->AddText(ImVec2(a.x + 4.0f, a.y + 2.0f), dim, "Profile (ft, nm)");
  dl->PopClipRect();
}

void procedure_layer_cai::ui_plate_legs_cai(const shown& s, const nav::procedure& p)
{
  (void)s;
  const paper pp    = paper_cai();
  const auto  parts = nav::procedure_route_cai(p, m_plate->runway, m_plate->enroute);
  const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;
  ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.05f));
  ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.10f));
  if (ImGui::BeginTable("##plate_legs", 4, flags))
  {
    ImGui::TableSetupColumn("Fix", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4.0f);
    ImGui::TableSetupColumn("Leg", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Alt (ft)", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.0f);
    ImGui::TableSetupColumn("Kt", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2.6f);
    ImGui::TableHeadersRow();
    for (const auto* t : parts)
    {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(1);
      const std::string part = t->name.empty() ? (p.kind == nav::proc_kind::approach ? std::string("Final approach") : std::string("Common route"))
                                               : (t->route_type == 'A' ? "Transition " + t->name : t->name);
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color_cai(p.kind, false)), "%s", part.c_str());
      bool missed = false;
      for (const auto& l : t->legs)
      {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        if (missed)
          ImGui::PushStyleColor(ImGuiCol_Text, color::mx_proc_missed);
        ImGui::TextUnformatted(l.fix.ident.c_str());
        ImGui::TableSetColumnIndex(1);
        ImGui::TextWrapped("%s", nav::leg_text_cai(l).c_str());
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(nav::altitude_text_cai(l).c_str());
        ImGui::TableSetColumnIndex(3);
        ImGui::TextUnformatted(nav::speed_text_cai(l).c_str());
        if (missed)
          ImGui::PopStyleColor();
        if (p.kind == nav::proc_kind::approach && l.is_map() && !missed)
        {
          missed = true;
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(1);
          ImGui::TextColored(color::mx_proc_missed, "Missed approach");
        }
      }
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleColor(3);
  for (const auto& pr : m_plate_path.problems)
    ImGui::TextColored(pp.warn, ICON_FA_EXCLAMATION_TRIANGLE " %s", pr.c_str());
}

void procedure_layer_cai::ui_plate_info_cai(const shown& s, const nav::procedure& p)
{
  const paper pp   = paper_cai();
  const auto  navs = s.ap->navaids_of_cai(p);
  if (!navs.empty())
  {
    ImGui::Spacing();
    ImGui::TextUnformatted("Navaids");
    for (const auto* n : navs)
    {
      if (n->kind == nav::fix_kind::dme && n->freq_mhz <= 0.0)
        continue;
      const std::string f = n->kind == nav::fix_kind::ndb ? fmt::format("{:.0f} kHz", n->freq_mhz) : fmt::format("{:.2f}", n->freq_mhz);
      ImGui::BulletText("%s  %s  %s  %s", n->ident.c_str(), n->type.c_str(), f.c_str(), n->name.c_str());
    }
  }
  for (const auto& m : s.ap->msa)
  {
    std::string t = "MSA " + m.center + " (" + std::to_string(m.sectors.empty() ? 25 : m.sectors.front().radius_nm) + " nm):";
    for (const auto& sec : m.sectors)
      t += m.sectors.size() == 1 ? fmt::format(" {} ft", sec.alt_ft) : fmt::format("  from {:03.0f}\xC2\xB0 {} ft", sec.from_deg, sec.alt_ft);
    ImGui::TextWrapped("%s", t.c_str());
  }
  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Text, pp.warn);
  ImGui::TextWrapped("For flight simulation only, not for real-world navigation. Landing minimums, terrain and notes are not in the data. "
                     "Open legs (dashed) end where the plane reaches its altitude or is turned.");
  ImGui::PopStyleColor();
}

} // namespace mx::ui
