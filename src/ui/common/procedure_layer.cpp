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

#include "core/engine/geo.hpp"
#include "core/util/status_board.hpp"
#include "core/log/log.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"
#include "ui/common/clipboard.hpp"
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

// a label with a light halo; false when it would overlap another label (not drawn).
// build 65: boxed = a thin frame around it (the altitude / speed boxes of a chart)
bool label_cai(world_map_view_cai& view, ImDrawList* dl, ImVec2 at, const std::string& text, ImU32 ink, bool boxed = false)
{
  const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
  const ImVec4 box(at.x - 2.0f, at.y, at.x + ts.x + 2.0f, at.y + ts.y);
  if (!view.claim_label_cai(box))
    return false;
  dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.z, box.w), k_col_halo, boxed ? 0.0f : 2.0f);
  if (boxed)
    dl->AddRect(ImVec2(box.x, box.y), ImVec2(box.z, box.w), ink, 0.0f, 0, 1.0f);
  dl->AddText(at, ink, text.c_str());
  return true;
}

// build 65: where a leg's fix is defined from: "TSV R-270 D5.0" ("" = the data has no navaid)
std::string nav_ref_text_cai(const nav::proc_leg& l)
{
  if (l.navaid.empty())
    return {};
  std::string t = l.navaid.ident;
  if (l.theta_deg)
    t += fmt::format(" R-{:03.0f}", *l.theta_deg);
  if (l.rho_nm)
    t += fmt::format(" D{:.1f}", *l.rho_nm);
  return t;
}

const char* tag_name_cai(procedure_layer_cai::plate_tag tag)
{
  switch (tag)
  {
    case procedure_layer_cai::plate_tag::limits: return "limits";
    case procedure_layer_cai::plate_tag::refs: return "refs";
    case procedure_layer_cai::plate_tag::courses: return "courses";
    case procedure_layer_cai::plate_tag::msa: return "msa";
    case procedure_layer_cai::plate_tag::briefing: return "briefing";
    case procedure_layer_cai::plate_tag::roles: return "roles";
    case procedure_layer_cai::plate_tag::descent: return "descent";
    case procedure_layer_cai::plate_tag::ils_plate: return "ils_plate";
  }
  return "";
}
constexpr procedure_layer_cai::plate_tag k_all_tags[] = { procedure_layer_cai::plate_tag::limits, procedure_layer_cai::plate_tag::refs,
                                                          procedure_layer_cai::plate_tag::courses, procedure_layer_cai::plate_tag::msa,
                                                          procedure_layer_cai::plate_tag::briefing, procedure_layer_cai::plate_tag::roles,
                                                          procedure_layer_cai::plate_tag::descent, procedure_layer_cai::plate_tag::ils_plate };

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

// 114 fix2: the button's text (the map's tool row works out its width from it)
std::string procedure_layer_cai::source_button_label_cai() const
{
  if (!m_service)
    return {};
  const auto& src = m_service->source_cai();
  return fmt::format(ICON_FA_ROUTE " {}{} " ICON_FA_CARET_DOWN, src.source == nav::nav_source::custom ? "Custom" : "X-Plane",
                     src.cycle.empty() ? std::string{} : " " + src.cycle);
}

bool procedure_layer_cai::ui_source_button_cai(std::string& source_text)
{
  if (!m_service)
    return false;
  const auto& src   = m_service->source_cai();
  const auto  label = source_button_label_cai();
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
  const bool had_plate = m_plate.has_value();
  if (single_cai())   // build 58: one procedure at a time (the default)
    hide_all_cai();
  shown s;
  s.icao    = ap->icao;
  s.kind    = p.kind;
  s.ident   = p.ident;
  s.ap      = ap;
  s.mag_var = m_sim != nullptr ? m_sim->magnetic_variation_cai(ap->lat, ap->lon).value_or(nav::k_default_mag_var_deg) : nav::k_default_mag_var_deg;
  s.paths   = build_paths_cai(*ap, p, s.mag_var);
  m_shown.push_back(std::move(s));
  if (had_plate && single_cai())   // build 58: an open plate switches to the new one
    open_plate_cai(ap->icao, p.kind, p.ident, {}, {}, true);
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

bool procedure_layer_cai::single_cai() const
{
  return m_settings == nullptr || m_settings->map_procedures_single;
}

// build 58: back to one: keep the plate's procedure, else the last one picked
void procedure_layer_cai::set_single_cai(bool single)
{
  if (m_settings == nullptr)
    return;
  m_settings->map_procedures_single = single;
  if (!single || m_shown.size() <= 1)
    return;
  const shown* keep = plate_shown_cai();
  if (keep == nullptr)
    keep = &m_shown.back();
  shown kept = *keep;
  m_shown.clear();
  m_shown.push_back(std::move(kept));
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
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", m_service->source_cai().label_cai().c_str());
  // build 56: "Hide procedures" on the source line (this airport's)
  bool any_here = false;
  for (const auto& sh : m_shown)
    any_here = any_here || sh.icao == icao;
  if (ap && any_here)
  {
    const char* label = ICON_FA_EYE_SLASH " Hide procedures";
    const float bw    = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - bw));
    if (ImGui::SmallButton(label))
      for (const auto& pr : ap->cifp.procedures)
        hide_cai(icao, pr.kind, pr.ident);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(("Hide " + icao + "'s procedures on the map (other airports stay)").c_str());
  }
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
  // build 58: one procedure at a time, or several
  if (m_settings != nullptr)
  {
    bool several = !m_settings->map_procedures_single;
    if (ImGui::Checkbox("Show several procedures", &several))
      set_single_cai(!several);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Off (default): checking a procedure replaces the one on the map. On: they add up.");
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
  for (const auto kind : { nav::proc_kind::approach, nav::proc_kind::sid, nav::proc_kind::star })
  {
    const std::size_t n = ap->count_cai(kind);
    if (n == 0)
      continue;
    // the colour of the kind, as on the map
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color_cai(kind, false)));
    // build 67: one procedure of a kind: its row with the kind in front, no tree node
    const bool single = n == 1;
    bool       open   = true;
    if (single)
    {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(kind_text_cai(kind).c_str());
      ImGui::SameLine();
    }
    else
      open = ImGui::TreeNodeEx(fmt::format("{}s ({})##{}", kind_text_cai(kind), n, static_cast<int>(kind)).c_str(),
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
    if (!single)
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
  // build 63 fix3: the open plate's procedure only switches its route
  const bool on_plate = m_plate && m_plate->icao == s.icao && m_plate->kind == s.kind && m_plate->ident == s.ident;
  t += on_plate ? "\nClick: show this route on the plate" : "\nClick: open its plate";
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
    std::string              ref;   // build 65
    std::string              role;  // build 68: "IAF", "FAF", ...
    bool                     fly_over{ false };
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
      if (d.ref.empty() && (l.theta_deg || l.rho_nm))
        d.ref = nav_ref_text_cai(l);
      if (d.role.empty())
        d.role = nav::fix_role_text_cai(l);
      d.fly_over = d.fly_over || nav::is_fly_over_cai(l);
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
    const bool roles = tag_on_cai(plate_tag::roles);
    if (roles && d.fly_over)   // build 68: a fly-over fix: a circle around it
      dl->AddCircle(c, 10.0f, k_col_ink, 20, 1.2f);
    if (ppd < k_proc_label_ppd || !view.show_labels)
      continue;
    // build 68: its role above the name
    if (roles && !d.role.empty()
        && label_cai(view, dl, ImVec2(c.x + 9.0f, c.y - 6.0f - ImGui::GetTextLineHeight() - 2.0f), d.role, color_cai(s.kind, d.role == "MAP")))
      ++m_drawn.roles;
    std::string text = d.f->ident;
    const bool  is_nav = d.f->kind == nav::fix_kind::vor || d.f->kind == nav::fix_kind::dme || d.f->kind == nav::fix_kind::ndb
                     || d.f->kind == nav::fix_kind::localizer;
    if (is_nav && d.f->freq_mhz > 0.0)
      text += d.f->kind == nav::fix_kind::ndb ? fmt::format(" {:.0f}", d.f->freq_mhz) : fmt::format(" {:.2f}", d.f->freq_mhz);
    label_cai(view, dl, ImVec2(c.x + 9.0f, c.y - 6.0f), text, k_col_ink);
    // build 65: by tag, each on its own line under the name (only where it fits)
    float y = c.y - 6.0f + ImGui::GetTextLineHeight() + 2.0f;
    if (tag_on_cai(plate_tag::limits) && ppd >= k_proc_limits_ppd && !d.limits.empty()
        && label_cai(view, dl, ImVec2(c.x + 9.0f, y), d.limits, k_col_ink, true))
    {
      ++m_drawn.limits;
      y += ImGui::GetTextLineHeight() + 2.0f;
    }
    if (tag_on_cai(plate_tag::refs) && ppd >= k_proc_refs_ppd && !d.ref.empty() && label_cai(view, dl, ImVec2(c.x + 9.0f, y), d.ref, k_col_ink))
      ++m_drawn.refs;
  }
}

void procedure_layer_cai::show_fix_note_cai(const nav::resolved_fix& fix)
{
  fix_note note;
  note.f        = fix;
  note.from_map = true;
  m_fix_note    = std::move(note);
  LOG_INFO("plate: note for navaid {} {}", fix.ident, fix.name);
}

void procedure_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered)
{
  m_drawn = drawn_count{};   // build 65
  // build 72: the idents the shown procedures name (the navaid layer does not label them again)
  m_named_idents.clear();
  for (const auto& shown_proc : m_shown)
    if (const nav::procedure* proc = shown_proc.ap->cifp.find_cai(shown_proc.kind, shown_proc.ident))
    {
      for (const auto& transition : proc->transitions)
        for (const auto& leg : transition.legs)
          if (!leg.fix.empty())
            m_named_idents.insert(leg.fix.ident);
      for (const auto* navaid : shown_proc.ap->navaids_of_cai(*proc))
        m_named_idents.insert(navaid->ident);
    }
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
    // build 60: fixes beyond k_plate_box_max_nm: an arrow on the box edge toward each, with its
    // name and distance ("EASON 62 nm"), like a chart's "not to scale" corner
    const ImVec2 mid((nw.x + se.x) * 0.5f, (nw.y + se.y) * 0.5f);
    const float  hw = (se.x - nw.x) * 0.5f;
    const float  hh = (se.y - nw.y) * 0.5f;
    const ImU32  ink = ImGui::ColorConvertFloat4ToU32(pp.ink);
    for (const auto& f : m_far)
    {
      const ImVec2 q  = view.to_screen_cai(f.lat, f.lon);
      const float  dx = q.x - mid.x;
      const float  dy = q.y - mid.y;
      if (std::abs(dx) < 1.0f && std::abs(dy) < 1.0f)
        continue;
      const float  t  = std::min(std::abs(dx) > 0.0f ? hw / std::abs(dx) : 1e9f, std::abs(dy) > 0.0f ? hh / std::abs(dy) : 1e9f);
      if (t >= 1.0f)
        continue;   // on screen inside the box (zoomed out a lot)
      const ImVec2 edge(mid.x + dx * t, mid.y + dy * t);
      const float  len = std::sqrt(dx * dx + dy * dy);
      const ImVec2 back(edge.x - dx / len * 14.0f, edge.y - dy / len * 14.0f);
      dl->AddLine(back, edge, ink, 1.5f);
      arrow_head_cai(dl, back, edge, ink);
      const std::string text = fmt::format("{} {:.0f} nm", f.ident, f.dist_nm);
      const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
      ImVec2            at(back.x - (dx < 0.0f ? 0.0f : ts.x), back.y - (dy < 0.0f ? 0.0f : ts.y));
      // build 63 fix4: zoomed out, the box can be smaller than the text (std::clamp with
      // max < min: undefined, MSVC debug stops): then only the arrow
      if (se.x - nw.x < ts.x + 4.0f || se.y - nw.y < ts.y + 4.0f)
        continue;
      at.x = std::clamp(at.x, nw.x + 2.0f, se.x - ts.x - 2.0f);
      at.y = std::clamp(at.y, nw.y + 2.0f, se.y - ts.y - 2.0f);
      dl->AddRectFilled(ImVec2(at.x - 2.0f, at.y), ImVec2(at.x + ts.x + 2.0f, at.y + ts.y), k_col_halo, 2.0f);
      dl->AddText(at, k_col_ink, text.c_str());
    }
  }
  // build 58: while a plate is open, its route is drawn strong and the procedure's other
  // transitions thin and faded
  const shown*                               plate_s = plate_shown_cai();
  std::vector<const nav::proc_transition*>   plate_route;
  if (plate_s != nullptr)
    if (const auto* pp = plate_s->ap->cifp.find_cai(plate_s->kind, plate_s->ident))
      plate_route = nav::procedure_route_cai(*pp, m_plate->runway, m_plate->enroute);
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
        const bool  lit   = (m_hover && m_hover->shown_index == si && m_hover->path_index == pi)
                         || (m_selected && m_selected->shown_index == si && m_selected->path_index == pi);
        const bool  faded = &s == plate_s && !lit
                          && std::find(plate_route.begin(), plate_route.end(), seg.transition) == plate_route.end();
        const float band  = faded ? k_proc_band_px * 0.5f : (lit ? k_proc_band_px * 1.4f : k_proc_band_px);
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()),
                        color_cai(s.kind, seg.missed, faded ? k_proc_band_alpha * 0.4f : (lit ? 0.55f : k_proc_band_alpha)), ImDrawFlags_None, band);
        const ImU32 line = color_cai(s.kind, seg.missed, faded ? k_proc_faded_alpha : 1.0f);
        if (seg.open)
        {
          dashed_line_cai(dl, pts, line, k_proc_line_px);
          arrow_head_cai(dl, pts[pts.size() - 2], pts.back(), line);
        }
        else
          dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), line, ImDrawFlags_None, k_proc_line_px);
      }
    draw_fixes_cai(view, dl, s);
    draw_courses_cai(view, dl, s, plate_route, &s == plate_s);   // build 65: after the fix names (they come first)
    if (plate_s == nullptr || &s == plate_s)
      draw_msa_cai(view, dl, s);   // build 66
  }
  if (m_hover)
    ui_tooltip_cai(hit_text_cai(*m_hover).c_str());
}

// build 65: course and distance on each leg line ("courses" tag): the data's course (magnetic;
// "T" when true) or the drawn line's, the data's distance or the drawn line's. An arc shows its
// distance only, an open leg (it ends where the plane decides) its course only, a hold nothing.
// On the plate's procedure only its route. Drawn where the line is long enough for the text.
void procedure_layer_cai::draw_courses_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s,
                                           const std::vector<const nav::proc_transition*>& route, bool faded_others) const
{
  if (!tag_on_cai(plate_tag::courses) || !view.show_labels || view.state_cai().ppd < k_proc_label_ppd)
    return;
  std::vector<ImVec2> pts;
  for (const auto& path : s.paths)
    for (const auto& seg : path.segments)
    {
      if (seg.hold || seg.points.size() < 2 || seg.transition == nullptr || seg.leg_index >= seg.transition->legs.size())
        continue;
      if (faded_others && std::find(route.begin(), route.end(), seg.transition) == route.end())
        continue;
      const auto& l   = seg.transition->legs[seg.leg_index];
      const bool  arc = l.path_term == "RF" || l.path_term == "AF";
      pts.clear();
      float total = 0.0f;
      for (const auto& g : seg.points)
      {
        pts.push_back(view.to_screen_cai(g.lat, g.lon));
        if (pts.size() > 1)
          total += std::hypot(pts.back().x - pts[pts.size() - 2].x, pts.back().y - pts[pts.size() - 2].y);
      }
      std::string text;
      if (!arc)
      {
        if (l.course_deg)
          text = fmt::format("{:03.0f}\xC2\xB0{}", *l.course_deg, l.course_true ? "T" : "");
        else if (!seg.open)
        {
          const double crs = std::fmod(engine::bearing_deg_cai(seg.points.front(), seg.points.back()) - s.mag_var + 720.0, 360.0);
          text             = fmt::format("{:03.0f}\xC2\xB0", crs);
        }
      }
      if (!seg.open)
      {
        double nm = 0.0;
        if (l.distance_nm && !l.hold_minutes)
          nm = *l.distance_nm;
        else
          for (std::size_t k = 1; k < seg.points.size(); ++k)
            nm += engine::distance_m_cai(seg.points[k - 1], seg.points[k]) / engine::k_m_per_nm;
        if (nm >= 0.05)
          text += (text.empty() ? "" : " ") + fmt::format("{:.1f}", nm);
      }
      if (text.empty())
        continue;
      const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
      if (total < ts.x + k_proc_course_room_px)
        continue;   // too short on screen: zoom in
      // the middle of the line (by length)
      float  half = total * 0.5f;
      ImVec2 mid  = pts.front();
      for (std::size_t k = 1; k < pts.size(); ++k)
      {
        const float d = std::hypot(pts[k].x - pts[k - 1].x, pts[k].y - pts[k - 1].y);
        if (d >= half && d > 0.0f)
        {
          mid = ImVec2(pts[k - 1].x + (pts[k].x - pts[k - 1].x) * half / d, pts[k - 1].y + (pts[k].y - pts[k - 1].y) * half / d);
          break;
        }
        half -= d;
      }
      if (label_cai(view, dl, ImVec2(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f), text, color_cai(s.kind, seg.missed)))
        ++m_drawn.courses;
    }
}

// build 66: the MSA circle ("msa" tag): the airport's first MSA whose centre is known, drawn
// on the map at its true size, with its sector lines and altitudes. Hidden while smaller than
// k_proc_msa_min_px. Sector bearings are TO the centre (magnetic unless the record says true).
void procedure_layer_cai::draw_msa_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const
{
  if (!tag_on_cai(plate_tag::msa) || s.ap == nullptr)
    return;
  for (std::size_t i = 0; i < s.ap->msa.size() && i < s.ap->msa_centers.size(); ++i)
  {
    const auto& m = s.ap->msa[i];
    const auto& c = s.ap->msa_centers[i];
    if (!c.found || m.sectors.empty())
      continue;
    const double radius_nm = m.sectors.front().radius_nm > 0 ? m.sectors.front().radius_nm : 25.0;
    const float  r_px      = static_cast<float>(radius_nm / 60.0) * view.state_cai().ppd;
    if (r_px < k_proc_msa_min_px)
      return;
    const engine::geo_point centre{ c.lat, c.lon };
    const double            r_m = radius_nm * engine::k_m_per_nm;
    const ImU32             ink = color::u32_cai(color::mx_proc_msa, 0.8f);
    // the ring
    std::vector<ImVec2> ring;
    for (int b = 0; b < 360; b += 5)
    {
      const auto g = engine::destination_cai(centre, static_cast<double>(b), r_m);
      ring.push_back(view.to_screen_cai(g.lat, g.lon));
    }
    dl->AddPolyline(ring.data(), static_cast<int>(ring.size()), ink, ImDrawFlags_Closed, 1.5f);
    const ImVec2 cs  = view.to_screen_cai(c.lat, c.lon);
    const double var = m.magnetic ? s.mag_var : 0.0;
    for (std::size_t k = 0; k < m.sectors.size(); ++k)
    {
      // the boundary goes out on the reciprocal of the bearing to the centre
      const double b_from = m.sectors[k].from_deg + 180.0 + var;
      const double b_to   = (m.sectors.size() > 1 ? m.sectors[(k + 1) % m.sectors.size()].from_deg : m.sectors[k].from_deg + 360.0) + 180.0 + var;
      if (m.sectors.size() > 1)
      {
        const auto g = engine::destination_cai(centre, b_from, r_m);
        dl->AddLine(cs, view.to_screen_cai(g.lat, g.lon), ink, 1.0f);
      }
      const double mid_b = m.sectors.size() == 1 ? 180.0 : b_from + std::fmod(std::fmod(b_to - b_from, 360.0) + 360.0, 360.0) * 0.5;
      const auto   g     = engine::destination_cai(centre, mid_b, r_m * 0.6);
      const ImVec2 at    = view.to_screen_cai(g.lat, g.lon);
      const std::string alt = std::to_string(m.sectors[k].alt_ft);
      const ImVec2      ts  = ImGui::CalcTextSize(alt.c_str());
      label_cai(view, dl, ImVec2(at.x - ts.x * 0.5f, at.y - ts.y * 0.5f), alt, ink);
    }
    const auto        gb  = engine::destination_cai(centre, 180.0, r_m);
    const ImVec2      cap = view.to_screen_cai(gb.lat, gb.lon);
    const std::string t   = fmt::format("MSA {} {:.0f} nm", m.center, radius_nm);
    label_cai(view, dl, ImVec2(cap.x - ImGui::CalcTextSize(t.c_str()).x * 0.5f, cap.y + 3.0f), t, ink);
    ++m_drawn.msa;
    return;   // the first one
  }
}

// build 66: the briefing lines: the airport's frequencies that matter for this kind of
// procedure (the first of each kind; all of them in the line's tooltip), the final course
// (an approach without a localizer course), the missed approach in words
std::vector<std::string> procedure_layer_cai::briefing_lines_cai(const std::string& icao, const nav::procedure& p) const
{
  std::vector<std::string> out;
  // ATIS, then: SID clearance / ground / tower / departure; STAR approach; approach approach / tower
  std::vector<int> codes;
  switch (p.kind)
  {
    case nav::proc_kind::sid: codes = { 1050, 1052, 1053, 1054, 1056 }; break;
    case nav::proc_kind::star: codes = { 1050, 1055 }; break;
    case nav::proc_kind::approach: codes = { 1050, 1055, 1054 }; break;
  }
  if (const auto it = m_freqs.find(icao); it != m_freqs.end())
  {
    std::string line;
    for (const int code : codes)
      for (const auto& f : it->second)
        if (f.code == code)
        {
          line += (line.empty() ? "" : "  \xC2\xB7  ") + fmt::format("{} {:.3f}", f.kind, f.mhz);
          break;
        }
    if (!line.empty())
      out.push_back(line);
  }
  if (p.kind == nav::proc_kind::approach)
  {
    if (const auto* fin = p.final_cai())
    {
      bool has_loc = false;
      for (const auto& l : fin->legs)
        has_loc = has_loc || (!l.navaid.empty() && l.navaid.section == 'P' && l.navaid.subsection == 'I');
      if (!has_loc)
        for (const auto& l : fin->legs)
          if (l.is_map() && l.course_deg)
          {
            out.push_back(fmt::format("Final course {:03.0f}\xC2\xB0{}", *l.course_deg, l.course_true ? " true" : ""));
            break;
          }
    }
    if (const auto t = nav::missed_approach_text_cai(p); !t.empty())
      out.push_back("Missed approach: " + t);
  }
  else if (const auto ta = nav::transition_altitude_cai(p))   // build 68
    out.push_back(fmt::format("Transition altitude {} ft", *ta));
  return out;
}

void procedure_layer_cai::ui_plate_briefing_cai(const shown& s, const nav::procedure& p)
{
  if (!tag_on_cai(plate_tag::briefing))
    return;
  const paper pp    = paper_cai();
  const auto  lines = briefing_lines_cai(s.icao, p);
  for (const auto& l : lines)
  {
    if (l.rfind("Missed approach: ", 0) == 0)
      ImGui::PushStyleColor(ImGuiCol_Text, color::mx_proc_missed);
    else
      ImGui::PushStyleColor(ImGuiCol_Text, pp.ink);
    ImGui::TextWrapped("%s", l.c_str());
    ImGui::PopStyleColor();
  }
  if (m_freqs.find(s.icao) == m_freqs.end())
    ImGui::TextColored(pp.dim, "Frequencies: open the airport's panel to read them");
}

// build 68: the rate of descent table ("descent" tag): ground speed, vertical speed on the
// glide path, FAF to MAP time. Approaches with a glide path only.
void procedure_layer_cai::ui_plate_descent_cai(const nav::procedure& p)
{
  if (!tag_on_cai(plate_tag::descent) || p.kind != nav::proc_kind::approach || !m_plate_profile.glide_deg)
    return;
  const auto dist = nav::faf_to_map_nm_cai(m_plate_profile);
  const auto rows = nav::descent_table_cai(*m_plate_profile.glide_deg, dist.value_or(0.0));
  if (rows.empty())
    return;
  const paper pp = paper_cai();
  const int   n  = static_cast<int>(rows.size());
  ImGui::PushStyleColor(ImGuiCol_TableBorderLight, ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.25f));
  if (ImGui::BeginTable("##plate_descent", n + 1, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit))
  {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextColored(pp.dim, "Gnd speed kt");
    for (int i = 0; i < n; ++i)
    {
      ImGui::TableSetColumnIndex(i + 1);
      ImGui::Text("%d", rows[static_cast<std::size_t>(i)].gs_kt);
    }
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextColored(pp.dim, "GP %.2f\xC2\xB0 fpm", *m_plate_profile.glide_deg);
    for (int i = 0; i < n; ++i)
    {
      ImGui::TableSetColumnIndex(i + 1);
      ImGui::Text("%d", rows[static_cast<std::size_t>(i)].fpm);
    }
    if (dist)
    {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextColored(pp.dim, "FAF-MAP %.1f nm", *dist);
      for (int i = 0; i < n; ++i)
      {
        ImGui::TableSetColumnIndex(i + 1);
        const int sec = rows[static_cast<std::size_t>(i)].seconds;
        ImGui::Text("%d:%02d", sec / 60, sec % 60);
      }
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleColor();
}

std::optional<std::string> procedure_layer_cai::plate_localizer_cai() const
{
  const shown* shown_proc = plate_shown_cai();
  if (shown_proc == nullptr)
    return std::nullopt;
  const nav::procedure* proc = shown_proc->ap->cifp.find_cai(shown_proc->kind, shown_proc->ident);
  if (proc == nullptr)
    return std::nullopt;
  for (const auto* navaid : shown_proc->ap->navaids_of_cai(*proc))
    if (navaid->kind == nav::fix_kind::localizer)
      return navaid->ident;
  return std::string{};   // a plate without a localizer (RNAV ...): no ILS line
}

// build 65: the tags (settings "plate_tags")
std::string& procedure_layer_cai::tags_text_cai()
{
  if (m_settings != nullptr)
    return m_settings->plate_tags;
  if (!m_tags_local)
    m_tags_local = settings::k_default_plate_tags;
  return *m_tags_local;
}

const std::string& procedure_layer_cai::tags_text_cai() const
{
  static const std::string k_default(settings::k_default_plate_tags);
  if (m_settings != nullptr)
    return m_settings->plate_tags;
  return m_tags_local ? *m_tags_local : k_default;
}

bool procedure_layer_cai::tag_on_cai(plate_tag tag) const
{
  const std::string& text = tags_text_cai();
  const std::string  name = tag_name_cai(tag);
  std::size_t        at   = 0;
  while (at <= text.size())
  {
    const std::size_t end = std::min(text.find(',', at), text.size());
    if (text.compare(at, end - at, name) == 0)
      return true;
    at = end + 1;
  }
  return false;
}

void procedure_layer_cai::set_tag_cai(plate_tag tag, bool on)
{
  std::string out;
  for (const auto candidate : k_all_tags)
    if (candidate == tag ? on : tag_on_cai(candidate))
      out += (out.empty() ? "" : ",") + std::string(tag_name_cai(candidate));
  tags_text_cai() = out;
}

void procedure_layer_cai::ui_tags_menu_cai()
{
  ImGui::TextUnformatted("Details shown");
  struct row
  {
    plate_tag   tag;
    const char* label;
    const char* tip;
  };
  const row rows[] = {
    { plate_tag::limits, "Altitude / speed limits", "A box under each fix with its limits (\"3000+\", \"250kt\"), when zoomed in." },
    { plate_tag::refs, "Navaid references", "Where a fix is defined from (\"TSV R-270 D5.0\"), zoomed in further; also the \"From\" column of the Legs." },
    { plate_tag::courses, "Courses and distances", "On each leg line (\"088\xC2\xB0 5.2\"), where the line is long enough." },
    { plate_tag::msa, "MSA circle", "The minimum sector altitude circle on the map, around its centre, with its sectors and altitudes." },
    { plate_tag::briefing, "Briefing", "On the plate's card: the airport's frequencies, the final course, the transition altitude and the missed approach in words." },
    { plate_tag::roles, "Fix roles", "IAF / IF / FAF / MAP over the fix names, and a circle around fly-over fixes." },
    { plate_tag::descent, "Descent table", "On an approach's card: the vertical speed on the glide path and the FAF to MAP time, by ground speed." },
    { plate_tag::ils_plate, "Only the plate's ILS line", "With a plate open, the map's ILS / LOC lines show only this approach's localizer; the others are hidden." },
  };
  for (const auto& r : rows)
  {
    bool on = tag_on_cai(r.tag);
    if (ImGui::Checkbox(r.label, &on))
      set_tag_cai(r.tag, on);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(r.tip);
  }
  // presets
  if (ImGui::SmallButton("Minimal"))
    tags_text_cai().clear();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Only the route and the fix names");
  ImGui::SameLine();
  if (ImGui::SmallButton("Standard"))
    tags_text_cai() = settings::k_default_plate_tags;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Limits, courses and distances, fix roles, briefing, descent table");
  ImGui::SameLine();
  if (ImGui::SmallButton("Full"))
    tags_text_cai() = settings::k_full_plate_tags;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Everything");
}

bool procedure_layer_cai::click_cai(world_map_view_cai& view, ImVec2 screen)
{
  // build 63 fix3: a fix or navaid first: its note opens, the map and the cards stay
  if (auto note = fix_hit_cai(view, screen))
  {
    LOG_TRACE(ui, "plate: click on fix {}: its note (no fit)", note->f.ident);
    m_fix_note = std::move(note);
    return true;
  }
  m_fix_note.reset();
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
  // build 63 fix3: the open plate's procedure: only its route changes (the part that was
  // clicked; a common part changes nothing). The box holds every route: no fit, the cards stay.
  if (m_plate && m_plate->icao == s.icao && m_plate->kind == s.kind && m_plate->ident == s.ident)
  {
    const std::string before = m_plate->runway + "|" + m_plate->enroute;
    if (!runway.empty())
      m_plate->runway = runway;
    if (!enroute.empty())
      m_plate->enroute = enroute;
    if (m_plate->runway + "|" + m_plate->enroute != before)
      m_plate_path_key.clear();
    LOG_TRACE(ui, "plate: click on a line of the open plate {}: route {} -> {}|{} (no fit)", s.ident, before, m_plate->runway, m_plate->enroute);
    return true;
  }
  LOG_TRACE(ui, "plate: click on a line of {} {}: open its plate (fit)", s.icao, s.ident);
  open_plate_cai(s.icao, s.kind, s.ident, runway, enroute, true);   // build 56: zoom so the plate fits beside the route
  return true;
}

// build 63 fix3: the fix or navaid of a shown procedure under the mouse (the nearest within
// k_proc_fix_hit_px), as a note: what it is, its limits in the procedure, where it is defined from
std::optional<procedure_layer_cai::fix_note> procedure_layer_cai::fix_hit_cai(const world_map_view_cai& view, ImVec2 screen) const
{
  std::optional<fix_note> best;
  float                   best_d = k_proc_fix_hit_px;
  auto lmbda_try = [&](const nav::resolved_fix* f, const shown& s, const nav::proc_leg* leg) {
    if (f == nullptr || !f->found)
      return;
    const ImVec2 c  = view.to_screen_cai(f->lat, f->lon);
    const float  dx = c.x - screen.x;
    const float  dy = c.y - screen.y;
    const float  d  = std::sqrt(dx * dx + dy * dy);
    const bool   same = best && best->f.ident == f->ident && best->f.region == f->region;
    if (d >= best_d && !same)
      return;
    if (!same)
    {
      best_d = d;
      best   = fix_note{};
      best->f         = *f;
      best->procedure = s.icao + " " + s.ident;
    }
    // its first limits, and where it is defined from (a leg that names it)
    if (leg == nullptr)
      return;
    if (best->limits.empty())
    {
      const auto a  = nav::altitude_text_cai(*leg);
      const auto sp = nav::speed_text_cai(*leg);
      best->limits  = (a.empty() ? std::string{} : a + " ft") + (sp.empty() ? std::string{} : (a.empty() ? "" : "  ") + sp + " kt");
    }
    if (best->defined.empty())
      best->defined = nav_ref_text_cai(*leg);   // build 65
  };
  for (const auto& s : m_shown)
  {
    const nav::procedure* p = s.ap->cifp.find_cai(s.kind, s.ident);
    if (p == nullptr)
      continue;
    for (const auto& t : p->transitions)
      for (const auto& l : t.legs)
        if (!l.fix.empty() && !(l.fix.section == 'P' && l.fix.subsection == 'G'))   // not the runway (drawn by the airport)
          lmbda_try(s.ap->fix_cai(l.fix), s, &l);
    for (const auto* n : s.ap->navaids_of_cai(*p))
      lmbda_try(n, s, nullptr);
  }
  return best;
}

// build 63 fix3: the fix note: beside its fix (it moves with the map, like the fix), over the cards
void procedure_layer_cai::ui_fix_note_cai(world_map_view_cai& view)
{
  if (!m_fix_note)
    return;
  if (m_shown.empty() && !m_fix_note->from_map)   // build 72: a map navaid's note needs no procedure
  {
    m_fix_note.reset();
    return;
  }
  const auto&  n  = *m_fix_note;
  const ImVec2 o  = view.origin_cai();
  const ImVec2 sz = view.size_cai();
  const ImVec2 c  = view.to_screen_cai(n.f.lat, n.f.lon);
  if (c.x < o.x || c.y < o.y || c.x > o.x + sz.x || c.y > o.y + sz.y)
    return;   // off screen: hidden until it is back
  const bool is_nav = n.f.kind == nav::fix_kind::vor || n.f.kind == nav::fix_kind::dme || n.f.kind == nav::fix_kind::ndb
                      || n.f.kind == nav::fix_kind::localizer;
  std::vector<std::string> lines;
  {
    std::string kind = !n.f.type.empty() ? n.f.type : (is_nav ? std::string("navaid") : std::string("waypoint"));
    lines.push_back(n.f.name.empty() ? kind : kind + "  " + n.f.name);
  }
  if (is_nav && n.f.freq_mhz > 0.0)
    lines.push_back(n.f.kind == nav::fix_kind::ndb ? fmt::format("{:.0f} kHz", n.f.freq_mhz) : fmt::format("{:.2f} MHz", n.f.freq_mhz));
  if (!n.limits.empty())
    lines.push_back(n.procedure + ":  " + n.limits);
  if (!n.defined.empty())
    lines.push_back("From " + n.defined);
  const std::string coord = world_map_view_cai::coord_text_cai(n.f.lat, n.f.lon);

  const float fs = ImGui::GetFontSize();
  float       w  = ImGui::CalcTextSize(coord.c_str()).x + fs * 2.5f;
  for (const auto& l : lines)
    w = std::max(w, ImGui::CalcTextSize(l.c_str()).x);
  w += ImGui::GetStyle().WindowPadding.x * 2.0f + 4.0f;
  w = std::max(w, fs * 10.0f);
  const float h = ImGui::GetFrameHeightWithSpacing() * 2.0f + ImGui::GetTextLineHeightWithSpacing() * static_cast<float>(lines.size())
                  + ImGui::GetStyle().WindowPadding.y * 2.0f;
  ImVec2 at(c.x + 12.0f, c.y + 12.0f);
  // build 67: kept left of the airport card (it is above the note): on the fix's left side
  // when there is no room on its right
  const float right = o.x + sz.x - view.inset_right_cai() - k_plate_card_margin_px;
  if (at.x + w > right)
    at.x = c.x - 12.0f - w;
  at.x = std::clamp(at.x, o.x + k_plate_card_margin_px, std::max(o.x + k_plate_card_margin_px, right - w));
  at.y = std::clamp(at.y, o.y + k_plate_card_margin_px, std::max(o.y + k_plate_card_margin_px, o.y + view.visible_height_cai() - h - k_plate_card_margin_px));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::k_panel_bg);
  bool close = false;
  if (ui_begin_floating_child_cai("##fix_note", at, ImVec2(w, h), ImGuiChildFlags_Borders,
                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
  {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(color::mx_proc_ink, "%s", n.f.ident.c_str());
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight()));
    if (ui_icon_button_cai("##fix_note_close", ICON_FA_TIMES, theme::k_button))
      close = true;
    for (const auto& l : lines)
      ImGui::TextUnformatted(l.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "%s", coord.c_str());
    ImGui::SameLine();
    if (ui_icon_button_cai("##fix_note_copy", ICON_FA_COPY, theme::k_button))
      copy_cai(fmt::format("{:.8f}, {:.8f}", n.f.lat, n.f.lon));
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Copy its position");
    card_wheel_cai(&view);   // build 64: the wheel zooms the map here too
  }
  ImGui::EndChild();
  view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
  ImGui::PopStyleColor();
  if (close)
    m_fix_note.reset();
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
  LOG_TRACE(ui, "plate: open {} {} route {}|{}{}", icao, ident, runway, enroute, fit ? " (fit)" : "");
  m_plate = plate{ icao, kind, ident, runway, enroute };
  m_drag_block = 0;   // build 63 fix3
  m_plate_path_key.clear();
  m_ref_ppd        = 0.0f;   // build 63: set by the fit (or the first frame)
  m_pin_side    = card_pin{};   // fix2
  m_pin_top     = card_pin{};
  m_pin_profile = card_pin{};
  m_cards_pinned.reset();   // 97 fix8: a new plate starts with the cards following the zoom
  m_top_content    = 0.0f;
  m_side_content   = 0.0f;
  m_bottom_content = 0.0f;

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

// 102 fix15: see procedure_layer.hpp
bool procedure_layer_cai::auto_zoom_cai() const
{
  return m_settings == nullptr || m_settings->plate_auto_zoom;
}

// build 63: the plate's cards scale with the map (the default), or keep their size
bool procedure_layer_cai::cards_scale_cai() const
{
  return m_settings == nullptr || m_settings->plate_cards_scale;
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
  // build 62: what the bottom card shows. Approaches: the profile. SIDs: the climb (initial
  // climb legs and the limits; charts have no profile for them). STARs: the profile when at
  // least two fixes have an altitude limit (a real descent), else the list of limits.
  {
    std::size_t with_alt = 0;
    for (const auto& pt : m_plate_profile.points)
      with_alt += pt.alt_ft ? 1u : 0u;
    if (p.kind == nav::proc_kind::approach)
      m_bottom = m_plate_profile.points.empty() ? bottom_card::none : bottom_card::profile;
    else if (p.kind == nav::proc_kind::star && with_alt >= 2)
      m_bottom = bottom_card::profile;
    else
      m_bottom = bottom_card::limits;
  }
  m_plate_path_key = key;
  // build 60: the box holds everything the procedure uses (not only the picked route), so it
  // stays the same whichever transition is picked: every transition's line, its fixes and
  // navaids (recommended navaids, arc centres), the runway(s). Points farther than
  // k_plate_box_max_nm from the airport stay outside: the box edge points to them.
  // An approach also gets room past the runway (where the missed approach turns).
  double min_lat = 90, max_lat = -90, min_lon = 180, max_lon = -180;
  m_far.clear();
  auto lmbda_add = [&](double lat, double lon) {
    min_lat = std::min(min_lat, lat);
    max_lat = std::max(max_lat, lat);
    min_lon = std::min(min_lon, lon);
    max_lon = std::max(max_lon, lon);
  };
  auto lmbda_near = [&](double lat, double lon) { return nav::distance_nm_cai(s.ap->lat, s.ap->lon, lat, lon) <= k_plate_box_max_nm; };
  auto lmbda_fix  = [&](const nav::fix_ref& r) {
    if (r.empty())
      return;
    const auto* f = s.ap->fix_cai(r);
    if (f == nullptr || !f->found)
      return;
    if (lmbda_near(f->lat, f->lon))
      lmbda_add(f->lat, f->lon);
    else if (std::none_of(m_far.begin(), m_far.end(), [&](const far_fix& x) { return x.ident == f->ident; }))
      m_far.push_back({ f->ident, f->lat, f->lon, nav::distance_nm_cai(s.ap->lat, s.ap->lon, f->lat, f->lon) });
  };
  for (const auto& path : s.paths)
    for (const auto& seg : path.segments)
      for (const auto& g : seg.points)
        if (lmbda_near(g.lat, g.lon))
          lmbda_add(g.lat, g.lon);
  for (const auto& t : p.transitions)
    for (const auto& l : t.legs)
    {
      lmbda_fix(l.fix);
      lmbda_fix(l.navaid);
      lmbda_fix(l.center);
    }
  std::vector<std::string> rws = p.runways_cai();
  if (std::find(rws.begin(), rws.end(), "ALL") != rws.end())
  {
    rws.clear();
    for (const auto& r : s.ap->cifp.runways)
      rws.push_back(r.ident);
  }
  for (const auto& rw : rws)
    if (const auto* t = s.ap->cifp.runway_cai(rw))
      lmbda_add(t->lat, t->lon);
  if (min_lat > max_lat)
    lmbda_add(s.ap->lat, s.ap->lon);
  const double kx = std::max(0.1, std::cos((min_lat + max_lat) * 0.5 * 3.14159265358979323846 / 180.0));
  // an approach: room past the runway, along the final approach course
  if (p.kind == nav::proc_kind::approach)
    if (const auto* fin = p.final_cai())
    {
      std::optional<nav::geo_point> faf, map;
      for (const auto& l : fin->legs)
      {
        const auto* f = l.fix.empty() ? nullptr : s.ap->fix_cai(l.fix);
        if (f == nullptr || !f->found)
          continue;
        if (l.is_faf())
          faf = nav::geo_point{ f->lat, f->lon };
        if (l.is_map())
          map = nav::geo_point{ f->lat, f->lon };
      }
      if (faf && map)
      {
        const double size_nm = std::max(max_lat - min_lat, (max_lon - min_lon) * kx) * 60.0;
        const double room_nm = std::max(k_plate_missed_room_min_nm, size_nm * k_plate_missed_room_part);
        const auto   past    = mx::engine::destination_cai(*map, mx::engine::bearing_deg_cai(*faf, *map), room_nm * mx::engine::k_m_per_nm);
        lmbda_add(past.lat, past.lon);
      }
    }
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

// build 57: the route first. It is fitted into the visible map with room kept for its
// details either beside it (a column, for a tall route) or above and below it (rows, for a
// wide one): whichever leaves the route bigger. That choice is the layout until the next fit.
void procedure_layer_cai::fit_sheet_cai(world_map_view_cai& view)
{
  // build 58: the blocks the user moved go back to the automatic layout
  ++m_fit_count;   // build 63 fix3
  m_drag_block  = 0;
  m_pin_side    = card_pin{};   // fix2: placed again after the fit
  m_pin_top     = card_pin{};
  m_pin_profile = card_pin{};
  const double fs     = static_cast<double>(ImGui::GetFontSize());
  const double vis_w  = static_cast<double>(view.visible_width_cai());
  const double vis_h  = static_cast<double>(view.visible_height_cai());   // build 71: above the status bar
  const double c_lat  = (m_sheet_min.lat + m_sheet_max.lat) * 0.5;
  const double c_lon  = (m_sheet_min.lon + m_sheet_max.lon) * 0.5;
  const double kx     = std::max(0.1, std::cos(c_lat * 3.14159265358979323846 / 180.0));
  const double span_y = std::max(1e-4, m_sheet_max.lat - m_sheet_min.lat);
  const double span_x = std::max(1e-4, (m_sheet_max.lon - m_sheet_min.lon) * kx);
  const double col_w  = fs * k_plate_column_em + 16.0;
  // build 60: the cards have fixed sizes
  const double top    = fs * static_cast<double>(m_fold_top ? 2.5f : k_plate_top_card_em) + 8.0;
  const double bot    = m_bottom == bottom_card::none ? 0.0 : fs * static_cast<double>(m_fold_profile ? 2.5f : k_plate_profile_height_em + 2.5f) + 8.0;
  const double ppd_col = std::min((vis_w - col_w - 16.0) * 0.95 / span_x, (vis_h - 16.0) * 0.95 / span_y);
  const double ppd_row = std::min((vis_w - 16.0) * 0.95 / span_x, (vis_h - top - bot - 16.0) * 0.95 / span_y);
  m_column             = ppd_col >= ppd_row;
  // 102 fix13 / fix15: the plate's airport in the middle of the map's free part, at
  // k_plate_open_zoom (a new plate resets the zoom); with auto zoom off (the "..." menu) the map
  // stays where it is, unless "Zoom to the plate" asked
  const bool   move_map = auto_zoom_cai() || m_fit_forced;
  m_fit_forced          = false;
  m_pins_placed         = 0;
  m_pins_outside        = 0;
  m_pins_noted          = false;
  if (!move_map)
  {
    m_ref_ppd = view.state_cai().ppd;   // the cards' normal size at the zoom it is
    LOG_TRACE(ui, "plate: fit #{} ({}), the map stays (auto zoom off)", m_fit_count, m_column ? "column" : "rows");
    return;
  }
  const shown* opened  = plate_shown_cai();
  const double ap_lat  = opened != nullptr && opened->ap ? opened->ap->lat : c_lat;
  const double ap_lon  = opened != nullptr && opened->ap ? opened->ap->lon : c_lon;
  const double ppd     = std::max(1.0, plate_ppd_for_zoom_cai(static_cast<double>(view.state_cai().ppd), view.zoom_level_cai(), k_plate_open_zoom));
  m_ref_ppd            = static_cast<float>(ppd);   // build 63: the cards' normal size at the zoom it opens at
  // 102 fix14: the airport itself in the middle (centre_on keeps it clear of the airport card's
  // side); no shift for the plate's cards
  view.center_on_cai(ap_lat, ap_lon, static_cast<float>(ppd));
  LOG_TRACE(ui, "plate: fit #{} ({}), on the airport at zoom {:.1f}", m_fit_count, m_column ? "column" : "rows", k_plate_open_zoom);
}

void procedure_layer_cai::ui_plate_cai(world_map_view_cai& view)
{
  // build 63 fix3: a card drag ends when the mouse is released anywhere, drawn card or not
  // (a card folded or too small on that frame kept its drag, and the next map pan moved it)
  if (m_drag_block != 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
  {
    LOG_TRACE(ui, "plate: card {} drag ends", m_drag_block);
    m_drag_block = 0;
  }
  for (auto& r : m_card_rect)
    r.reset();
  const shown* s = plate_shown_cai();
  if (s == nullptr)
  {
    m_plate.reset();
    ui_fix_note_cai(view);
    return;
  }
  const nav::procedure* p = s->ap->cifp.find_cai(s->kind, s->ident);
  if (p == nullptr)
  {
    ui_fix_note_cai(view);
    return;
  }
  update_plate_path_cai(*s, *p);
  if (m_fit_sheet && map_mode_cai())
  {
    fit_sheet_cai(view);
    if (view.on_user_moved)
      view.on_user_moved();   // stop following the plane
    // build 56: once more on the next frame, when the blocks have their real heights
    m_fit_again = !m_fit_again;
    m_fit_sheet = m_fit_again;
  }
  else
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
  ui_fix_note_cai(view);   // build 63 fix3: over the cards
}

std::optional<ImVec4> procedure_layer_cai::card_rect_cai(int id) const
{
  if (id < 0 || id >= static_cast<int>(m_card_rect.size()))
    return std::nullopt;
  return m_card_rect[static_cast<std::size_t>(id)];
}

// the build 52 plate: a panel on the left of the map
void procedure_layer_cai::ui_plate_window_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  m_card_scale = 1.0f;   // build 63
  const paper  pp = paper_cai();
  const ImVec2 o  = view.origin_cai();
  const ImVec2 sz = view.size_cai();
  const float  w  = std::min(ImGui::GetFontSize() * k_plate_width_em, sz.x * 0.6f);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(pp.bg.x, pp.bg.y, pp.bg.z, opacity_cai()));
  if (ui_begin_floating_child_cai("##plate", ImVec2(o.x + 6.0f, o.y + 6.0f), ImVec2(w, view.visible_height_cai() - 12.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoMove))   // fix2: a drag here never moves the Map window
  {
    ui_plate_title_cai(view, s, p);
    if (m_plate)
    {
      ui_plate_choices_cai(s, p);
      ui_plate_facts_cai(s, p);
      ui_plate_briefing_cai(s, p);   // build 66
      ui_plate_descent_cai(p);       // build 68
      ui_plate_plan_cai(s, p);
      if (m_bottom != bottom_card::none)   // build 62: profile, or the climb / descent limits
      {
        ImGui::TextColored(paper_cai().dim, "%s", bottom_title_cai(p));
        ui_plate_bottom_cai(s, p, ImGui::GetFontSize() * k_plate_profile_height_em);
      }
      ui_plate_legs_cai(s, p);
      ui_plate_info_cai(s, p);
    }
  }
  ImGui::EndChild();
  view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());   // build 58 fix1
  ImGui::PopStyleColor();
}

// build 53: the plate as a sheet on the map: the title block on its top edge, the profile on
// its bottom edge (both kept inside the map area); the map is the plan view
// build 58: a block is moved by pressing on its empty part (not a button, picker or slider)
// and dragging; it then keeps its offset from the sheet's corner (it moves and zooms with the
// map). A double-click on its empty part puts it back in the automatic layout. Call inside
// the block (between BeginChild and EndChild).
void procedure_layer_cai::drag_block_cai(const world_map_view_cai& view, int id, card_pin& pin)
{
  // build 63 fix2: a drag moves the card's pinned place; a double-click puts it back where it
  // first appeared. fix6: the place is a map position (lat, lon)
  if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered())
  {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (m_drag_block == 0)   // build 64: how the card answers the mouse (shown after a short wait)
      ui_tooltip_cai("Drag: move this card. Double-click: put it back.\nWheel: zoom the map. Ctrl+wheel: scroll this card.");
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
      pin.at       = pin.first;
      m_drag_block = 0;
      return;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
      m_drag_block = id;
      LOG_TRACE(ui, "plate: card {} drag starts", id);
    }
  }
  if (m_drag_block == id)
  {
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
      m_drag_block = 0;
    else if (pin.at && m_drag_frame != ImGui::GetFrameCount())   // once a frame
    {
      m_drag_frame = ImGui::GetFrameCount();
      const ImVec2 now = view.to_screen_cai(pin.at->lat, pin.at->lon);
      const auto [lat, lon] = view.to_lat_lon_cai(ImVec2(now.x + ImGui::GetIO().MouseDelta.x, now.y + ImGui::GetIO().MouseDelta.y));
      pin.at = card_pin::geo{ lat, lon };
    }
  }
}

// build 64: on the map the cards are part of the plate lying on it, so the wheel zooms the map
// there too; Ctrl+wheel scrolls the card's list (the innermost one that can scroll: a list
// inside a card calls this before its card does). The cards have NoScrollWithMouse.
void procedure_layer_cai::card_wheel_cai(world_map_view_cai* view)
{
  const ImGuiIO& io = ImGui::GetIO();
  if (io.MouseWheel == 0.0f || m_wheel_frame == ImGui::GetFrameCount() || !ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
    return;
  if (io.KeyCtrl)
  {
    if (ImGui::GetScrollMaxY() <= 0.0f)
      return;   // nothing to scroll here: the card around it may
    ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() - io.MouseWheel * ImGui::GetTextLineHeightWithSpacing() * k_plate_wheel_lines, 0.0f,
                                 ImGui::GetScrollMaxY()));
  }
  else if (view != nullptr)
    view->zoom_at_cai(io.MousePos, io.MouseWheel > 0.0f ? k_map_wheel_zoom : 1.0f / k_map_wheel_zoom);
  else
    return;   // a list inside a card: the card zooms the map
  m_wheel_frame = ImGui::GetFrameCount();
}

// build 53: the plate as a sheet on the map. build 60: fixed-size cards on the box's edges
// (the column beside a tall box; the top card above and the bottom card below a wide one).
// build 63: by default the cards scale with the map, like a printed plate lying on it: at the
// fitted zoom they have their normal size, zoomed out they get smaller (content hidden, only
// their outline, when the text would be too small to read), zoomed in bigger (up to
// k_plate_scale_max). Their height fits their content (up to their maximum), so a short list
// leaves no empty band. Settings > plate "Cards: scale with the map" off = build 60's fixed size.
float plate_cards_shown_scale_cai(float zoom_scale, std::optional<float> pinned)
{
  return pinned.value_or(zoom_scale);
}

plate_title_fit plate_title_fit_cai(float full_w, float short_w, float room)
{
  if (full_w <= room)
    return plate_title_fit::full;
  if (short_w <= room)
    return plate_title_fit::no_ident;
  return plate_title_fit::cut;
}

bool plate_tools_folded_cai(float room, int tools, float tool_w, float title_min_w)
{
  return room - static_cast<float>(tools) * tool_w < title_min_w;
}

float plate_card_scale_cai(float ppd, float fitted_ppd, double min_zoom, bool scaled)
{
  if (!scaled)
    return 1.0f;
  const double floor_ppd = std::exp2(min_zoom) * static_cast<double>(k_map_zoom_tile_px) / 360.0;   // zoom_level_cai() inverted
  const double reference = std::max(static_cast<double>(fitted_ppd), floor_ppd);
  return static_cast<float>(std::clamp(static_cast<double>(ppd) / reference, 0.0, 1.0));
}

void procedure_layer_cai::ui_plate_sheet_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  // 102 fix15: every card of the new plate was placed outside the view (last frame): say so once
  if (!m_pins_noted && m_pins_placed > 0 && m_pins_placed == m_pins_outside)
  {
    m_pins_noted = true;
    mx::util::status_board_instance_cai().info_cai("The plate's cards are outside the view: zoom out to see them");
  }
  struct in_sheet_guard   // build 64: m_in_sheet while the cards are drawn
  {
    bool& f;
    explicit in_sheet_guard(bool& flag) : f(flag) { f = true; }
    ~in_sheet_guard() { f = false; }
    in_sheet_guard(const in_sheet_guard&)            = delete;
    in_sheet_guard& operator=(const in_sheet_guard&) = delete;
  } guard(m_in_sheet);
  const paper  pp   = paper_cai();
  const ImVec2 o    = view.origin_cai();
  const ImVec2 sz   = view.size_cai();
  const float  base = ImGui::GetFontSize();
  const ImVec2 nw   = view.to_screen_cai(m_sheet_max.lat, m_sheet_min.lon);
  const ImVec2 se   = view.to_screen_cai(m_sheet_min.lat, m_sheet_max.lon);
  const float  ppd  = view.state_cai().ppd;
  if (m_ref_ppd <= 0.0f)
    m_ref_ppd = ppd;
  const bool  scaled = cards_scale_cai();
  // build 63: the cards shrink as the map zooms out (normal size at the fitted zoom and closer)
  // build 81 fix2: and never full size below m_card_min_zoom (a fit in a small map)
  const float zoom_scale = plate_card_scale_cai(ppd, m_ref_ppd, m_card_min_zoom, scaled);
  // 97 fix8: pinned, the cards keep the size they had (the procedure still zooms); never an outline
  const bool  pinned = scaled && m_cards_pinned.has_value();
  const float scale  = plate_cards_shown_scale_cai(zoom_scale, pinned ? std::optional<float>(m_cards_pinned->scale) : std::nullopt);
  const float fs     = base * scale;   // the cards' text size
  const bool  tiny   = !pinned && fs < k_plate_min_text_px;   // too small to read: only the cards' outlines
  m_card_scale       = scale;
  m_zoom_scale_now   = zoom_scale;
  // build 63 fix3: the cards stay inside the whole map area; the airport panel (drawn later)
  // may cover them. The visible part (left of the airport panel) is used for their first place.
  const float vl     = o.x + view.inset_left_cai() + k_plate_card_margin_px;
  const float vr     = o.x + sz.x - view.inset_right_cai() - k_plate_card_margin_px;   // the visible part
  const float vt     = o.y + k_plate_card_margin_px;
  const float vb     = o.y + view.visible_height_cai() - k_plate_card_margin_px;   // build 71: above the status bar
  // build 63 fix6: a card is pinned to the map where it first appeared (beside the box): its
  // top-left corner is a lat / lon, so it pans and zooms with the map and the procedure, like a
  // printed plate lying on it (its size follows the zoom out, see "scale"). A drag moves it.
  // Not kept inside the map area: panned away, it goes off screen with its procedure.
  auto lmbda_at = [&](card_pin& pin, ImVec2 dflt) {
    // 97 fix3: docked (the Flight page's small map): the main card in the top-left corner, the
    // profile beside the procedure but always inside the view; nothing pans away
    if (m_docked)
    {
      if (&pin != &m_pin_profile)
        return ImVec2(vl, vt);
      return ImVec2(std::clamp(dflt.x, vl, std::max(vl, vr - 40.0f)), std::clamp(dflt.y, vt, std::max(vt, vb - 40.0f)));
    }
    if (!pin.at && !m_fit_sheet)   // pinned once the fit is done (its second frame)
    {
      // 102 fix15: its first place is its own place on the paper, even outside the view (zoom
      // out to see it); before, it was pushed into the view (over the airport)
      ++m_pins_placed;
      if (dflt.x > vr || dflt.y > vb || dflt.x + k_plate_card_seen_px < vl || dflt.y + k_plate_card_seen_px < vt)
        ++m_pins_outside;
      const auto [lat, lon] = view.to_lat_lon_cai(dflt);
      pin.at    = card_pin::geo{ lat, lon };
      pin.first = pin.at;
      LOG_TRACE(ui, "plate: card {} pinned at {:.5f}, {:.5f}", &pin == &m_pin_side ? 1 : (&pin == &m_pin_top ? 2 : 3), lat, lon);
    }
    return pin.at ? view.to_screen_cai(pin.at->lat, pin.at->lon) : dflt;
  };
  const ImGuiStyle& st     = ImGui::GetStyle();
  const float       pad    = st.WindowPadding.y * 2.0f;
  const float       row_h  = std::max(ImGui::GetFrameHeight(), base + 8.0f);   // the title row (reference size)
  // 97 fix9: the title row is never lower than its icons (they keep k_plate_icon_min_px)
  const float       icon_row = std::max(fs + 8.0f, k_plate_icon_min_px + 8.0f);
  const float       fold_h = std::max((row_h + pad + 2.0f) * scale, icon_row + pad + 2.0f);
  const ImVec4      bg(pp.bg.x, pp.bg.y, pp.bg.z, std::max(opacity_cai(), 0.85f));   // cards: text stays readable
  const ImU32       bg32   = ImGui::ColorConvertFloat4ToU32(bg);
  const ImU32       edge32 = ImGui::ColorConvertFloat4ToU32(ImVec4(pp.ink.x, pp.ink.y, pp.ink.z, 0.6f));

  // a card: tiny = only its outline on the map; else a child window at the cards' text size
  auto lmbda_outline = [&](ImVec2 at, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), bg32, 3.0f);
    dl->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), edge32, 3.0f);
    // a few grey lines: "there is text here, zoom in"
    for (float y = at.y + 4.0f; y + 2.0f < at.y + size.y - 3.0f && y < at.y + 40.0f; y += 6.0f)
      dl->AddLine(ImVec2(at.x + 4.0f, y), ImVec2(at.x + size.x * 0.7f, y), edge32, 1.0f);
  };
  auto lmbda_details = [&](bool with_bottom) {
    ui_plate_choices_cai(s, p);
    ui_plate_facts_cai(s, p);
    ui_plate_briefing_cai(s, p);   // build 66
    // 102 fix18: the column's main card: the profile right after the briefing (the missed
    // approach), seen without scrolling; the descent table under it
    m_column_bottom_y = -1.0f;
    if (with_bottom && m_bottom != bottom_card::none)
    {
      m_column_bottom_y = ImGui::GetCursorPosY();
      ImGui::TextColored(pp.dim, "%s", bottom_title_cai(p));
      ui_plate_bottom_cai(s, p, fs * k_plate_profile_height_em);
    }
    m_column_descent_y = ImGui::GetCursorPosY();
    ui_plate_descent_cai(p);       // build 68
    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (ImGui::TreeNode("Legs"))
    {
      ui_plate_legs_cai(s, p);
      ImGui::TreePop();
    }
    ui_plate_info_cai(s, p);
  };
  ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
  if (!tiny)
    ImGui::PushFont(nullptr, fs);

  if (m_column)
  {
    const float w      = std::min(base * k_plate_column_em, vr - vl) * scale;
    const bool  open   = !m_fold_top;
    const float max_h  = std::min(base * k_plate_column_h_em, vb - vt);
    const float h      = open ? std::min(m_side_content > 0.0f ? m_side_content : max_h, max_h) * scale : fold_h;
    const bool  right  = (vr - se.x) >= (nw.x - vl);
    const ImVec2 at    = lmbda_at(m_pin_side, ImVec2(right ? se.x + 8.0f * scale : nw.x - 8.0f * scale - w, nw.y))   /* fix2: top on the box's top */;
    m_top_shown_open   = open;
    m_card_rect[1]     = ImVec4(at.x, at.y, at.x + w, at.y + h);   // fix3
    if (tiny)
      lmbda_outline(at, ImVec2(w, h));
    else
    {
      set_floating_free_cai(!m_docked);   // 97 fix3: pinned cards pan with the map (docked: kept inside)
      ui_push_map_clip_cai();   // 97 fix4: cut at the map area (under the tool row), not moved
      if (ui_begin_floating_child_cai("##plate_side", at, ImVec2(w, h), ImGuiChildFlags_Borders,
                                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar))   // fix2
      {
        ui_plate_title_cai(view, s, p);   // build 70 fix2: the title row stays; the rest scrolls under it
        if (m_plate && open)
        {
          const float title_h = ImGui::GetCursorPosY();
          if (ImGui::BeginChild("##plate_side_body", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse))
          {
            lmbda_details(true);   // build 62 / 102 fix18: the profile inside, after the briefing
            m_side_content = (title_h + ImGui::GetCursorPosY() + st.WindowPadding.y) / scale;   // build 63: fit to content
            drag_block_cai(view, 1, m_pin_side);
            card_wheel_cai(&view);   // build 64
          }
          ImGui::EndChild();
        }
        drag_block_cai(view, 1, m_pin_side);
        card_wheel_cai(&view);   // build 64
      }
      ImGui::EndChild();
      ui_pop_map_clip_cai();   // 97 fix4
      view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());   // build 58 fix1
    }
    if (!tiny)
      ImGui::PopFont();
    ImGui::PopStyleColor();
    return;
  }

  // rows: the top card above the box, the bottom card below it
  const float w_min    = base * k_plate_block_min_em * scale;   // build 63 fix4: max never below min (narrow map)
  const float w_zoom   = std::clamp(se.x - nw.x, w_min, std::max(w_min, std::min(base * k_plate_block_max_em * scale, scaled ? 1e9f : vr - vl)));
  const float w        = pinned && m_cards_pinned->row_w > 0.0f ? m_cards_pinned->row_w : w_zoom;   // 97 fix8
  m_row_w_now          = w;
  const bool  top_open = !m_fold_top;
  const float top_max  = base * k_plate_top_card_em;
  const float top_h    = top_open ? std::min(m_top_content > 0.0f ? m_top_content : top_max, top_max) * scale : fold_h;
  const ImVec2 top_at  = lmbda_at(m_pin_top, ImVec2(nw.x, nw.y - top_h));
  m_top_shown_open     = top_open;
  m_card_rect[2]       = ImVec4(top_at.x, top_at.y, top_at.x + w, top_at.y + top_h);   // fix3
  if (tiny)
    lmbda_outline(top_at, ImVec2(w, top_h));
  else
  {
    set_floating_free_cai(!m_docked);   // 97 fix3: pinned cards pan with the map (docked: kept inside)
    ui_push_map_clip_cai();   // 97 fix4: cut at the map area (under the tool row), not moved
    if (ui_begin_floating_child_cai("##plate_top", top_at, ImVec2(w, top_h), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse))   // fix2
    {
      ui_plate_title_cai(view, s, p);
      const float title_end = ImGui::GetCursorPosY();
      if (m_plate && top_open)
      {
        // build 60: the details scroll in their own area under the title row
        if (ImGui::BeginChild("##plate_top_body", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse))
        {
          lmbda_details(false);
          // build 63: fit to content (the title row + the details), in reference pixels
          m_top_content = (title_end + ImGui::GetCursorPosY() + st.WindowPadding.y * 2.0f + 2.0f) / scale;
          drag_block_cai(view, 2, m_pin_top);
          card_wheel_cai(&view);   // build 64
        }
        ImGui::EndChild();
      }
      drag_block_cai(view, 2, m_pin_top);
      card_wheel_cai(&view);   // build 64
    }
    ImGui::EndChild();
    ui_pop_map_clip_cai();   // 97 fix4
    view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());   // build 58 fix1
  }

  if (m_plate && m_bottom != bottom_card::none)
  {
    const bool  prof_open = !m_fold_profile;
    const float body_max  = base * k_plate_profile_height_em;
    // the profile keeps its height; a list fits its content
    const float body_h = m_bottom == bottom_card::profile ? body_max : std::min(m_bottom_content > 0.0f ? m_bottom_content : body_max, body_max);
    const float ph     = prof_open ? std::max((body_h + row_h + pad + 4.0f) * scale, body_h * scale + icon_row + pad + 4.0f) : fold_h;
    const ImVec2 at    = lmbda_at(m_pin_profile, ImVec2(nw.x, se.y));
    m_card_rect[3]     = ImVec4(at.x, at.y, at.x + w, at.y + ph);   // fix3
    if (tiny)
      lmbda_outline(at, ImVec2(w, ph));
    else
    {
      set_floating_free_cai(!m_docked);   // 97 fix3: pinned cards pan with the map (docked: kept inside)
      ui_push_map_clip_cai();   // 97 fix4: cut at the map area (under the tool row), not moved
      if (ui_begin_floating_child_cai("##plate_profile", at, ImVec2(w, ph), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse))   // fix2
      {
        ImGui::PushFont(nullptr, std::max(fs, k_plate_icon_min_px));   // 97 fix8: readable icons
        if (ui_icon_button_cai("##fold_profile", prof_open ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_RIGHT, theme::k_button))
          m_fold_profile = !m_fold_profile;
        if (ImGui::IsItemHovered())
          ui_tooltip_cai(prof_open ? "Fold this card to one line" : "Open this card");
        if (scaled)   // 97 fix8: the same pin as on the main card
        {
          ImGui::SameLine();
          ui_cards_pin_button_cai("##pin_profile");
        }
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(bottom_title_cai(p));
        if (prof_open)
          ui_plate_bottom_cai(s, p, body_h * scale);
        drag_block_cai(view, 3, m_pin_profile);
        card_wheel_cai(&view);   // build 64
      }
      ImGui::EndChild();
      ui_pop_map_clip_cai();   // 97 fix4
      view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());   // build 58 fix1
    }
  }
  if (!tiny)
    ImGui::PopFont();
  ImGui::PopStyleColor();
}

// 97 fix8: the pin (shared by the main and profile cards): the cards keep the size they have now
void procedure_layer_cai::toggle_cards_pin_cai()
{
  if (m_cards_pinned)
  {
    m_cards_pinned.reset();
    LOG_TRACE(ui, "plate: the cards follow the zoom again");
  }
  else
  {
    m_cards_pinned = pinned_size{ m_zoom_scale_now, m_row_w_now };
    LOG_TRACE(ui, "plate: the cards' size is pinned (scale {:.2f}, width {:.0f} px)", m_zoom_scale_now, m_row_w_now);
  }
}

void procedure_layer_cai::ui_cards_pin_button_cai(const char* id)
{
  const bool on = m_cards_pinned.has_value();
  if (ui_pin_size_button_cai(id, on))
    toggle_cards_pin_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(on ? "Pinned size. Click: follow the zoom again"
                      : "Pin the cards' size: they stop shrinking or growing with the zoom (both cards)");
}

void procedure_layer_cai::ui_plate_title_cai(world_map_view_cai& view, const shown& s, const nav::procedure& p)
{
  (void)view;
  std::string title;
  std::string short_title;   // 97 fix8: without the procedure id
  if (p.kind == nav::proc_kind::approach)
  {
    const auto rw = nav::runway_of_approach_cai(p.ident);
    short_title   = fmt::format("{}  {} {}", s.icao, nav::approach_type_text_cai(p.ident), rw.empty() ? std::string("circling") : rw);
    title         = fmt::format("{}  ({})", short_title, p.ident);
  }
  else
  {
    title       = fmt::format("{}  {} {}", s.icao, p.ident, p.kind == nav::proc_kind::sid ? "SID" : "STAR");
    short_title = title;
  }
  const bool  on_map = map_mode_cai();
  const float fs     = ImGui::GetFontSize();
  const float icon_fs = std::max(fs, k_plate_icon_min_px);   // 97 fix8: the icons stay readable
  ImGui::PushFont(nullptr, icon_fs);
  if (on_map)   // build 56: fold the title block to this line
  {
    // build 59: the chevron shows what is on screen; opening always opens (zooming out for room)
    if (ui_icon_button_cai("##fold_top", m_top_shown_open ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_RIGHT, theme::k_button))
      m_fold_top = !m_fold_top;   // build 60: the cards no longer fold by themselves
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(m_top_shown_open ? "Fold the plate to this line" : "Show the plate's details");
    ImGui::SameLine();
  }
  const float sp      = ImGui::GetStyle().ItemSpacing.x;
  const float tool_w  = ui_icon_button_width_cai(ICON_FA_LIST_UL) + sp;   // one icon and its gap
  ImGui::PopFont();

  // the tools, on the right: pin (on the map's cards), details, settings, fit (on the map), close.
  // build 57: paper, opacity and mode are in one menu, so the tools fit on the title row
  const bool  pin_ok  = m_in_sheet && cards_scale_cai();
  const int   tools   = 2 + (pin_ok ? 1 : 0) + (m_settings != nullptr ? 1 : 0) + (on_map ? 1 : 0);
  const float right   = ImGui::GetContentRegionMax().x;
  const float title_x = ImGui::GetCursorPosX();
  const float room    = right - title_x;
  const bool  folded  = plate_tools_folded_cai(room, tools, tool_w, fs * k_plate_title_min_em);   // 97 fix8
  const float tools_w = static_cast<float>(folded ? 2 : tools) * tool_w;
  const float title_room = std::max(0.0f, room - tools_w);
  std::string shown_title;
  switch (plate_title_fit_cai(ImGui::CalcTextSize(title.c_str()).x, ImGui::CalcTextSize(short_title.c_str()).x, title_room))
  {
    case plate_title_fit::full:
      shown_title = title;
      break;
    case plate_title_fit::no_ident:
      shown_title = short_title;
      break;
    case plate_title_fit::cut:
      shown_title = ui_fit_text_cai(short_title, title_room);
      break;
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color_cai(p.kind, false)));
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(shown_title.c_str());
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(title.c_str());
  // 97 fix8: after the title's end (the old code read the next line's start, so the tools could
  // sit on the title)
  const float title_end = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX() + sp;
  ImGui::SameLine(std::max(title_end, right - tools_w + sp));

  auto lmbda_cfg = [&]() {
    const float fh = ImGui::GetFrameHeight();
    struct swatch
    {
      const char* key;
      ImVec4      col;
      const char* tip;
    };
    const swatch sw[] = { { "white", ImVec4(1, 1, 1, 1), "White" },
                          { "yellow", ImVec4(1.0f, 0.98f, 0.82f, 1.0f), "Pale yellow (easy on the eyes)" },
                          { "black", ImVec4(0.07f, 0.07f, 0.09f, 1.0f), "Black" } };
    ImGui::TextUnformatted("Paper");
    for (const auto& x : sw)
    {
      ImGui::SameLine();
      ImGui::PushID(x.key);
      if (ImGui::ColorButton("##paper", x.col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha, ImVec2(fh, fh)))
        m_settings->plate_paper = x.key;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(x.tip);
      if (m_settings->plate_paper == x.key)
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), color::u32_cai(color::mx_copied_yellow), 0.0f, 0, 2.0f);
      ImGui::PopID();
    }
    ImGui::TextUnformatted("Opacity");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    int pct = static_cast<int>(opacity_cai() * 100.0f + 0.5f);
    if (ImGui::SliderInt("##plate_alpha", &pct, static_cast<int>(k_plate_min_alpha * 100.0f), 100, "%d%%"))
      m_settings->plate_opacity = static_cast<float>(pct) / 100.0f;
    if (ImGui::RadioButton("On the map (moves and zooms with it)", on_map))
    {
      m_settings->plate_mode = "map";
      m_fit_sheet            = true;
    }
    if (ImGui::RadioButton("As a window (left side)", !on_map))
      m_settings->plate_mode = "window";
    // build 63
    ImGui::Separator();
    ImGui::Checkbox("Cards scale with the map", &m_settings->plate_cards_scale);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("On: like a printed plate, the cards get smaller as you zoom out (zoom in to read them). Off: the cards keep their size.");
  };

  ImGui::PushFont(nullptr, icon_fs);
  if (folded)
  {
    // 97 fix8: a short row: the tools in one menu
    if (ui_icon_button_cai("##plate_more", ICON_FA_ELLIPSIS_H, theme::k_button))
      ImGui::OpenPopup("##plate_more_menu");
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("More: pin the size, details, paper, zoom to the plate");
    if (ImGui::BeginPopup("##plate_more_menu"))
    {
      if (pin_ok && ImGui::MenuItem("Pin the cards' size", nullptr, m_cards_pinned.has_value()))
        toggle_cards_pin_cai();
      if (ImGui::BeginMenu("Procedure details"))
      {
        ui_tags_menu_cai();
        ImGui::EndMenu();
      }
      if (m_settings != nullptr && ImGui::BeginMenu("Paper, opacity, mode"))
      {
        lmbda_cfg();
        ImGui::EndMenu();
      }
      if (on_map && ImGui::MenuItem("Zoom to the plate"))
      {
        m_fit_sheet  = true;
        m_fit_forced = true;   // 102 fix15: asked for: the map moves even with auto zoom off
      }
      // 102 fix15: opt-out: a new plate leaves the map where it is
      if (m_settings != nullptr && on_map)
        ImGui::MenuItem("Centre and zoom on the airport when a plate opens", nullptr, &m_settings->plate_auto_zoom);
      ImGui::EndPopup();
    }
    ImGui::SameLine();
  }
  else
  {
    if (pin_ok)
    {
      ui_cards_pin_button_cai("##pin_main");
      ImGui::SameLine();
    }
    // build 68: the details shown (tags), one click away
    if (ui_icon_button_cai("##plate_tags", ICON_FA_LIST_UL, theme::k_button))   // build 71: "Details" (list icon)
      ImGui::OpenPopup("##plate_tags_menu");
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Procedure details: what the plate shows (limits, courses, fix roles, MSA, briefing, ...). Also in the map's Details menu.");
    if (ImGui::BeginPopup("##plate_tags_menu"))
    {
      ui_tags_menu_cai();
      ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (m_settings != nullptr)
    {
      if (ui_icon_button_cai("##plate_cfg", ICON_FA_COG, theme::k_button))
        ImGui::OpenPopup("##plate_cfg_menu");
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Paper, opacity, and plate on the map or as a window");
      if (ImGui::BeginPopup("##plate_cfg_menu"))
      {
        lmbda_cfg();
        ImGui::EndPopup();
      }
      ImGui::SameLine();
    }
    if (on_map)
    {
      if (ui_icon_button_cai("##plate_fit", ICON_FA_CROSSHAIRS, theme::k_button))
        m_fit_sheet = true;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Zoom the map to the plate (the route, and its details beside it)");
      ImGui::SameLine();
    }
  }
  if (ui_icon_button_cai("##plate_close", ICON_FA_TIMES, theme::k_button))
    m_plate.reset();
  ImGui::PopFont();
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
    {
      m_plate_path_key.clear();
      m_fit_sheet = true;   // build 56: zoom to the new route
    }
  }
  else
  {
    const bool sid = p.kind == nav::proc_kind::sid;
    if (combo_cai("Runway##pr", m_plate->runway, part_names_cai(p, sid ? "14FT" : "369S"), "(first)"))
    {
      m_plate_path_key.clear();
      m_fit_sheet = true;   // build 56: zoom to the new route
    }
    ImGui::SameLine();
    if (combo_cai("Transition##pe", m_plate->enroute, part_names_cai(p, sid ? "36SV" : "147F"), "(none)"))
    {
      m_plate_path_key.clear();
      m_fit_sheet = true;   // build 56: zoom to the new route
    }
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
  const float bottom = a.y + sz.y - fs * 3.6f;   // build 56: two rows of names, then the distances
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
  float name_right[2] = { -1e9f, -1e9f };   // build 56: the right end of the last name on each row
  float alt_right     = -1e9f;
  float alt_y         = -1e9f;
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
      {
        // build 56: a limit that would touch the one before it goes under its point
        const ImVec2 ts = ImGui::CalcTextSize(pt.alt_text.c_str());
        ImVec2       at(q.x + 3.0f, q.y - fs * 1.1f);
        if (at.x < alt_right + 4.0f && std::abs(at.y - alt_y) < fs)
          at.y = q.y + 4.0f;
        dl->AddText(at, ink, pt.alt_text.c_str());
        alt_right = at.x + ts.x;
        alt_y     = at.y;
      }
    }
    // the name under the line, with FAF / MAP; build 56: names that would touch take turns
    // on two rows
    std::string name = pt.ident + (pt.faf ? " FAF" : "") + (pt.map ? " MAP" : "");
    const float tw   = ImGui::CalcTextSize(name.c_str()).x;
    const float nx   = std::clamp(x - tw * 0.5f, a.x + 2.0f, std::max(a.x + 2.0f, a.x + sz.x - tw - 2.0f));   // fix4: max >= min
    int         row  = 0;
    if (nx < name_right[0] + 6.0f)
      row = nx < name_right[1] + 6.0f ? (name_right[0] < name_right[1] ? 0 : 1) : 1;
    dl->AddText(ImVec2(nx, bottom + 2.0f + static_cast<float>(row) * fs), ink, name.c_str());
    name_right[row] = nx + tw;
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
    dl->AddText(ImVec2(x - ImGui::CalcTextSize(text.c_str()).x * 0.5f, bottom + fs * 2.2f), dim, text.c_str());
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
  // build 65: where the fix is defined from. build 70 fix1: under the leg's text, not its own
  // column (on a narrow card a fifth column squeezed "Leg" to one letter per line)
  const bool refs = tag_on_cai(plate_tag::refs);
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
        if (const std::string from = refs ? nav_ref_text_cai(l) : std::string{}; !from.empty())
          ImGui::TextDisabled("From %s", from.c_str());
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
  // build 56: navaids and MSA folded, the first one on the folded line
  auto lmbda_nav_text = [](const nav::resolved_fix* n) {
    const std::string f = n->kind == nav::fix_kind::ndb ? fmt::format("{:.0f} kHz", n->freq_mhz) : fmt::format("{:.2f}", n->freq_mhz);
    return fmt::format("{}  {}  {}  {}", n->ident, n->type, f, n->name);
  };
  auto lmbda_msa_text = [](const nav::msa_record& m) {
    std::string t = m.center + " (" + std::to_string(m.sectors.empty() ? 25 : m.sectors.front().radius_nm) + " nm):";
    for (const auto& sec : m.sectors)
      t += m.sectors.size() == 1 ? fmt::format(" {} ft", sec.alt_ft) : fmt::format("  from {:03.0f}\xC2\xB0 {} ft", sec.from_deg, sec.alt_ft);
    return t;
  };
  std::vector<const nav::resolved_fix*> shown_navs;
  for (const auto* n : navs)
    if (!(n->kind == nav::fix_kind::dme && n->freq_mhz <= 0.0))
      shown_navs.push_back(n);
  if (shown_navs.size() == 1)   // build 67: one: a plain line, no tree node
    ImGui::TextWrapped("Navaid: %s", lmbda_nav_text(shown_navs.front()).c_str());
  else if (!shown_navs.empty())
  {
    const std::string head = fmt::format("Navaids: {}{}###navs", lmbda_nav_text(shown_navs.front()),
                                         shown_navs.size() > 1 ? fmt::format("  (+{})", shown_navs.size() - 1) : std::string{});
    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (ImGui::TreeNode(head.c_str()))
    {
      for (const auto* n : shown_navs)
        ImGui::BulletText("%s", lmbda_nav_text(n).c_str());
      ImGui::TreePop();
    }
  }
  if (s.ap->msa.size() == 1)   // build 67: one: a plain line
    ImGui::TextWrapped("MSA %s", lmbda_msa_text(s.ap->msa.front()).c_str());
  else if (!s.ap->msa.empty())
  {
    const std::string head = fmt::format("MSA {}{}###msa", lmbda_msa_text(s.ap->msa.front()),
                                         s.ap->msa.size() > 1 ? fmt::format("  (+{})", s.ap->msa.size() - 1) : std::string{});
    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (ImGui::TreeNode(head.c_str()))
    {
      for (const auto& m : s.ap->msa)
        ImGui::TextWrapped("MSA %s", lmbda_msa_text(m).c_str());
      ImGui::TreePop();
    }
  }
  // build 57: one short line; the whole note in its tooltip
  ImGui::TextColored(pp.warn, ICON_FA_INFO_CIRCLE " Simulation only \xC2\xB7 no minimums");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("For flight simulation only, not for real-world navigation. Landing minimums, terrain and notes are not in the data. "
                   "Open legs (dashed) end where the plane reaches its altitude or is turned.");
}

// build 62: the bottom card's title
const char* procedure_layer_cai::bottom_title_cai(const nav::procedure& p) const
{
  if (m_bottom == bottom_card::profile)
    return "Profile (ft, nm)";
  return p.kind == nav::proc_kind::sid ? "Climb" : (p.kind == nav::proc_kind::star ? "Descent limits" : "Limits");
}

// build 62: the profile, or a list: the legs that climb / fly a heading (their end is the
// plane's) and every fix with an altitude or speed limit, in flying order
void procedure_layer_cai::ui_plate_bottom_cai(const shown& s, const nav::procedure& p, float height)
{
  (void)s;
  if (m_bottom == bottom_card::profile)
  {
    ui_plate_profile_cai(p, height);
    return;
  }
  const paper pp = paper_cai();
  // build 64: on the map, Ctrl+wheel scrolls this list and the wheel zooms the map (its card does it)
  if (ImGui::BeginChild("##plate_limits", ImVec2(0.0f, height), ImGuiChildFlags_None,
                        ImGuiWindowFlags_NoMove | (m_in_sheet ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None)))
  {
    bool any = false;
    for (const auto* t : nav::procedure_route_cai(p, m_plate->runway, m_plate->enroute))
    {
      if (!t->name.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color_cai(p.kind, false)), "%s", t->name.c_str());
      for (const auto& l : t->legs)
      {
        const std::string alt   = nav::altitude_text_cai(l);
        const std::string speed = nav::speed_text_cai(l);
        const bool        open  = l.fix.empty()
                          || (l.path_term.size() == 2
                              && (l.path_term[0] == 'V' || l.path_term == "CA" || l.path_term == "CI" || l.path_term == "CD" || l.path_term == "CR"
                                  || l.path_term == "FA" || l.path_term == "FM"));
        if (alt.empty() && speed.empty() && !open)
          continue;
        any = true;
        if (open)
          ImGui::BulletText("%s%s", nav::leg_text_cai(l).c_str(), speed.empty() ? "" : fmt::format(", {} kt", speed).c_str());
        else
          ImGui::BulletText("%s  %s%s%s", l.fix.ident.c_str(), alt.empty() ? "" : (alt + " ft").c_str(), (!alt.empty() && !speed.empty()) ? "  " : "",
                            speed.empty() ? "" : (speed + " kt").c_str());
      }
    }
    if (!any)
      ImGui::TextColored(pp.dim, "No altitude or speed limits in the data: expect ATC's.");
    // build 63: its content height, in reference pixels (the card fits it next frame)
    m_bottom_content = (ImGui::GetCursorPosY() + 2.0f) / std::max(m_card_scale, 0.01f);
    if (m_in_sheet)
      card_wheel_cai(nullptr);   // build 64: Ctrl+wheel scrolls this list
  }
  ImGui::EndChild();
}

} // namespace mx::ui
