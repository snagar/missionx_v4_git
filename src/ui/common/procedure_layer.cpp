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
  m_selected.reset();
  m_hover.reset();
}

void procedure_layer_cai::hide_all_cai()
{
  m_shown.clear();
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
  t += "\nClick: select (the plate comes in a later build)";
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
  return true;
}

} // namespace mx::ui
