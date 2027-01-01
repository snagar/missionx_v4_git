// =====================================================================================
// ui/designer/inspector_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the inspector (see inspector_panel.hpp for the flow of one edit).
// =====================================================================================

#include "core/mission/io/paths.hpp"
#include "ui/designer/inspector_panel.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <variant>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "core/activation/features.hpp"
#include "core/db/xp_db_service.hpp"
#include "core/db/xp_queries.hpp"
#include "ui/common/plane_type_combo.hpp"
#include "ui/designer/airport_targets.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include "core/db/sqlite_db.hpp"
#include "core/designer/edit_ops.hpp"
#include "core/engine/runner.hpp"
#include "core/designer/rename_ops.hpp"
#include "core/mission/defaults.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fields.hpp"
#include "ui/common/label_colors.hpp"
#include "ui/common/severity_style.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/designer_access.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

namespace mm  = mx::mission;
namespace ops = mx::designer::ops;
using mx::designer::item_kind;
using mx::designer::item_ref;

// ---- finders (const and non-const) -----------------------------------------------------

template <class M>
auto* leg_in_cai(M& m, const std::string& id)
{
  decltype(&m.flight_plan.legs.front()) out = nullptr;
  for (auto& l : m.flight_plan.legs)
    if (l.id == id)
      out = &l;
  return out;
}

template <class M>
auto* task_in_cai(M& m, const std::string& leg_id, const std::string& id)
{
  decltype(&m.flight_plan.legs.front().tasks.front()) out = nullptr;
  if (auto* l = leg_in_cai(m, leg_id))
    for (auto& t : l->tasks)
      if (t.id == id)
        out = &t;
  return out;
}

template <class M>
auto* marker_in_cai(M& m, const std::string& leg_id, std::size_t index)
{
  decltype(&m.flight_plan.legs.front().markers.front()) out = nullptr;
  if (auto* l = leg_in_cai(m, leg_id); l != nullptr && index < l->markers.size())
    out = &l->markers[index];
  return out;
}

template <class M>
auto* instance_in_cai(M& m, const std::string& leg_id, const std::string& id)
{
  decltype(&m.instances.front()) out  = nullptr;
  auto*                          list = &m.instances;
  if (!leg_id.empty())
  {
    auto* l = leg_in_cai(m, leg_id);
    if (l == nullptr)
      return out;
    list = &l->instances;
  }
  for (auto& in : *list)
    if (in.id == id)
      out = &in;
  return out;
}

template <class List>
auto* by_id_cai(List& list, const std::string& id)
{
  decltype(&list.front()) out = nullptr;
  for (auto& x : list)
    if (x.id == id)
      out = &x;
  return out;
}

// A section title inside a form.
void ui_section_title_cai(const char* title)
{
  ImGui::Spacing();
  ui_separator_help_cai(title, nullptr, true);
}

// The "mandatory" three-way choice.
bool ui_mandatory_cai(std::optional<bool>& value)
{
  return ui_optional_bool_cai("##mand", value, "default (yes)", "yes", "no", field_width_cai());
}

// A heading field with a ✈ capture button.
bool ui_heading_cai(const char* id, std::optional<double>& value, const form_ctx& ctx)
{
  ImGui::PushID(id);
  // build 48: shown and stored with at most 2 decimals
  std::optional<double> shown = value ? std::optional<double>(mm::round_heading_cai(*value)) : std::nullopt;
  bool changed = ui_number_field_cai("##hdg", shown, "deg", 80.0f * ImGui::GetFontSize() / theme::k_body_font_size, "none (north)");
  if (changed)
    value = shown ? std::optional<double>(mm::round_heading_cai(*shown)) : std::nullopt;
  ImGui::SameLine();
  if (ui_icon_button_cai("##caph", ICON_FA_PLANE))
  {
    value   = std::round(ctx.sim.plane_cai().heading_deg);
    changed = true;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Capture: the plane's heading now");
  ImGui::PopID();
  return changed;
}

// A score band row: low .. high, weight.
bool ui_score_band_cai(const char* name, std::optional<mm::score_band>& band)
{
  ImGui::PushID(name);
  bool changed = false;
  bool use     = band.has_value();
  if (ImGui::Checkbox(name, &use))
  {
    if (use)
      band = mm::score_band{ 0.0, 1.0, 1.0, {} };
    else
      band.reset();
    changed = true;
  }
  if (band)
  {
    const float w = 70.0f * ImGui::GetFontSize() / theme::k_body_font_size;
    ImGui::SameLine(label_width_cai());
    changed |= ui_required_number_cai("##low", band->low, nullptr, w);
    ImGui::SameLine();
    ImGui::TextUnformatted("..");
    ImGui::SameLine();
    changed |= ui_required_number_cai("##high", band->high, nullptr, w);
    ImGui::SameLine();
    ImGui::TextUnformatted("weight");
    ImGui::SameLine();
    changed |= ui_required_number_cai("##w", band->weight, nullptr, w);
  }
  ImGui::PopID();
  return changed;
}

// A screen of the end: image + text.
bool ui_end_screen_cai(const char* name, const char* name_file, std::optional<mm::end_screen>& screen)
{
  ImGui::PushID(name);
  bool changed = false;
  bool use     = screen.has_value();
  if (ImGui::Checkbox(name, &use))
  {
    if (use)
      screen = mm::end_screen{};
    else
      screen.reset();
    changed = true;
  }
  if (screen)
  {
    ImGui::Indent();
    ui_label_cai("image", "A file in the mission's images/ folder.");
    changed |= ui_opt_text_cai("##img", screen->image, field_width_cai(), "none, e.g. success.png");
    changed |= ui_opt_text_block_cai("##txt", "text", screen->text, std::string("end_") + name_file + ".txt");
    ImGui::Unindent();
  }
  ImGui::PopID();
  return changed;
}

} // namespace


// The id field. See inspector_panel.hpp.
template <class Fn>
bool inspector_panel_cai::ui_id_field_cai(const std::string& id, const char* label, Fn lmbda_rename)
{
  ui_label_cai(label, "Lowercase letters, digits and _ only.\nRenaming also updates every place that uses this id.");
  std::string edited = id;
  if (!ui_id_text_field_cai("##id", edited, field_width_cai()))   // build 49: lower case as typed
    return false;
  if (!ops::is_valid_id_cai(edited))
  {
    m_session.set_status_cai("Not a valid id: \"" + edited + "\" (lowercase letters, digits and _ only)", true);
    return false;
  }
  // try on a copy first, so a refused rename leaves no undo step
  mm::mission trial = m_session.doc_cai().mission_cai();
  if (!lmbda_rename(trial, edited))
  {
    m_session.set_status_cai("The id \"" + edited + "\" is already used", true);
    return false;
  }
  m_session.doc_cai().apply_cai("rename " + id + " to " + edited, [&](mm::mission& x) { lmbda_rename(x, edited); });
  return true;
}

// Draws the header and the form. See inspector_panel.hpp.
void inspector_panel_cai::ui_draw_cai()
{
  if (!mx::activation::has_feature_cai(mx::activation::feature::designer))
  {
    ui_designer_access_cai(m_session.settings_cai());   // build 100: how to open it
    return;
  }
  if (!m_session.has_mission_cai())
  {
    // build 26: nothing to edit before a mission is open
    ui_close_button_cai(false);   // build 79 fix3
    ui_wrapped_text_cai("No mission open. Use New mission or Open... in the Designer window to start.", &theme::k_text_dim);
    return;
  }

  m_session.ui_shortcuts_cai();
  auto&          doc = m_session.doc_cai();
  const item_ref sel = doc.selected_cai();
  const form_ctx ctx{ doc.mission_cai(), m_session.sim_cai(), m_session.settings_cai().units, sel.leg, &m_session };

  const float bar_h = (ImGui::GetFrameHeightWithSpacing()) * 2.0f + ImGui::GetStyle().ItemSpacing.y * 2.0f;
  // the 3D object preview: about a third of the window when open, a header when closed
  const bool  show_preview = m_preview != nullptr && !selected_object_file_cai().empty();
  const float header_h     = ImGui::GetFrameHeightWithSpacing();
  const float preview_h    = !show_preview ? 0.0f
                             : m_session.settings_cai().designer_preview_open
                                 ? std::max(ImGui::GetContentRegionAvail().y / 3.0f, 8.0f * ImGui::GetFrameHeight()) + header_h
                                 : header_h;
  // the form leaves the window's minimize corner free, so its scrollbar never covers the
  // button (build 34)
  ui_top_bar_cai();   // build 35: fixed; the form scrolls below it
  ImGui::BeginChild("##form", ImVec2(0, -(bar_h + preview_h)), ImGuiChildFlags_None);
  switch (sel.kind)
  {
    case item_kind::none:
      m_header_kind.clear();
      m_header_id.clear();
      ui_wrapped_text_cai("Select an item in the outline to edit it here.");
      break;
    case item_kind::mission_info: ui_mission_info_cai(ctx); break;
    case item_kind::start:        ui_start_cai(ctx); break;
    case item_kind::briefer:      ui_briefer_cai(ctx); break;
    case item_kind::variables:    ui_variables_cai(ctx); break;
    case item_kind::scoring:      ui_scoring_cai(ctx); break;
    case item_kind::gps:          ui_gps_cai(ctx); break;
    case item_kind::leg:          ui_leg_cai(ctx); break;
    case item_kind::task:         ui_task_cai(ctx); break;
    case item_kind::marker:       ui_marker_cai(ctx); break;
    case item_kind::instance:     ui_instance_cai(ctx); break;
    case item_kind::trigger:      ui_trigger_cai(ctx); break;
    case item_kind::message:      ui_message_cai(ctx); break;
    case item_kind::object:       ui_object_cai(ctx); break;
    case item_kind::end_mission:  ui_end_mission_cai(ctx); break;
  }
  ImGui::Dummy(ImVec2(0.0f, ImGui::GetFontSize() * 1.5f));   // room after the last row (FIXES D48)
  ImGui::EndChild();
  if (show_preview)
    ui_preview_cai(preview_h - header_h);
  ui_positions_bar_cai();
}

std::string inspector_panel_cai::selected_object_file_cai() const
{
  const auto& doc = m_session.doc_cai();
  const auto& m   = doc.mission_cai();
  const auto  sel = doc.selected_cai();
  std::string object_id;
  switch (sel.kind)
  {
    case item_kind::object: object_id = sel.id; break;
    case item_kind::instance:
      if (const auto* in = instance_in_cai(m, sel.leg, sel.id))
        object_id = in->object;
      break;
    case item_kind::marker:
      if (const auto* mk = marker_in_cai(m, sel.leg, sel.index))
      {
        if (const auto* single = std::get_if<mm::marker_single>(&mk->kind))
          object_id = single->object;
        else if (const auto* ring = std::get_if<mm::marker_ring>(&mk->kind))
          object_id = ring->object;
      }
      break;
    default: break;
  }
  if (object_id.empty())
    return {};
  for (const auto& o : m.objects)
    if (o.id == object_id)
      return o.file;
  return {};
}

// The 3D object preview (step 14b-1): its open / closed state is a setting.
void inspector_panel_cai::ui_preview_cai(float height)
{
  auto& settings = m_session.settings_cai();
  ImGui::SetNextItemOpen(settings.designer_preview_open, ImGuiCond_Always);
  const bool open = ui_collapsing_header_cai(ICON_FA_CUBE " Preview");
  if (open != settings.designer_preview_open)
    settings.designer_preview_open = open;
  if (!open || m_preview == nullptr)
    return;
  const auto& file = m_session.doc_cai().file_cai();
  m_preview->ui_draw_cai("##inspector_preview", selected_object_file_cai(), {}, file.empty() ? std::filesystem::path{} : mx::mission::io::pack_folder_cai(file),
                         ImVec2(0.0f, std::max(height, 4.0f * ImGui::GetFrameHeight())));
}

std::string position_text_cai(double lat, double lon)
{
  return fmt::format("{:.6f}, {:.6f}", lat, lon);
}

// Plane and camera now, with copy buttons. A fixed label column (FIXES D5).
void inspector_panel_cai::ui_positions_bar_cai()
{
  ImGui::Separator();
  const bool  imperial = m_session.settings_cai().units == mx::settings::unit_system::imperial;
  const auto& sim      = m_session.sim_cai();
  auto lmbda_height = [&](double m) { return imperial ? fmt::format("{:.0f} ft", m * 3.28084) : fmt::format("{:.0f} m", m); };
  auto lmbda_row    = [&](const char* id, const char* icon, const char* label, const std::string& text, const std::string& copy_text) {
    ImGui::PushID(id);
    const float x0 = ImGui::GetCursorPosX();   // the row's start: the columns are measured from here
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(icon);
    ImGui::SameLine(x0 + ImGui::GetFontSize() * 1.9f);
    ImGui::TextColored(theme::k_text_dim, "%s", label);
    ImGui::SameLine(x0 + ImGui::GetFontSize() * 6.2f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f));
    if (ui_icon_button_cai("##copy", ICON_FA_COPY, theme::k_button, false, can_copy_cai()))
      copy_cai(copy_text);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(can_copy_cai() ? "Copy lat, lon" : ("Copying needs " + copy_needs_cai()).c_str());
    ImGui::PopID();
  };
  if (!sim.is_ready_cai())
  {
    ImGui::TextColored(theme::k_text_dim, "Waiting for X-Plane to load the plane and the world...");
    return;
  }
  const auto p = sim.plane_cai();
  const auto c = sim.camera_cai();
  lmbda_row("plane", ICON_FA_PLANE, "Plane",
            fmt::format("{}   {} AGL   hdg {:.0f}   {}", position_text_cai(p.lat, p.lon), lmbda_height(p.agl_m), p.heading_deg,
                        p.on_ground ? "on the ground" : "in the air"),
            position_text_cai(p.lat, p.lon));
  lmbda_row("camera", ICON_FA_EYE, "Camera",
            fmt::format("{}   {} AGL   hdg {:.0f}", position_text_cai(c.lat, c.lon), lmbda_height(c.agl_m), c.heading_deg),
            position_text_cai(c.lat, c.lon));
}

// Kind, id and the item's problems.
void inspector_panel_cai::ui_header_cai(const char* kind_name, const std::string& id)
{
  // build 35: the title and Save are drawn in the fixed bar above the form (ui_top_bar_cai);
  // here the form only says what it shows, and lists the item's problems.
  m_header_kind = kind_name;
  m_header_id   = id;
  auto& doc     = m_session.doc_cai();
  const auto results = mx::designer::item_results_cai(doc.mission_cai(), doc.report_cai(), doc.selected_cai());
  for (std::size_t i = 0; i < results.size(); ++i)
  {
    const auto& r       = results[i];
    const auto  color   = severity_color_cai(r.level);
    ImGui::PushID(static_cast<int>(i));
    ImGui::TextColored(color, "%s", severity_icon_cai(r.level));
    ImGui::SameLine();
    ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 12.0f));
    ImGui::TextColored(color, "%s", r.text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f));
    if (ui_icon_button_cai("##copy", ICON_FA_COPY, theme::k_button, false, can_copy_cai()))
      copy_cai(r.path + "  " + r.text);
    ImGui::PopID();
  }
  if (!results.empty())
    ImGui::Separator();
}

// The fixed bar above the form (build 35): the item's kind and id, Save at the right, and
// the window's minimize corner kept free. The form's scrollbar starts below it.
// build 79 fix3: closes the Inspector window (the Designer's Windows menu or the outline's
// buttons open it again); on the current line, at its right
void inspector_panel_cai::ui_close_button_cai(bool same_line)
{
  auto* windows = m_session.windows_cai();
  if (windows == nullptr)
    return;
  const float width = ui_icon_button_width_cai(ICON_FA_TIMES);
  // fix4: after an item the cursor is already on the next line, so the caller says "same line"
  if (same_line)
    ImGui::SameLine();
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - width - ui_top_right_reserve_cai()));
  if (ui_icon_button_cai("##close_inspector", ICON_FA_TIMES))
  {
    windows->set_open_cai(designer_session_cai::k_inspector_id, false);
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Close the Inspector (open it again from the Designer's Windows menu)");
}

void inspector_panel_cai::ui_top_bar_cai()
{
  auto& doc = m_session.doc_cai();
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 3.0f);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(m_header_kind.empty() ? "Inspector" : m_header_kind.c_str());
  if (!m_header_id.empty())
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s", m_header_id.c_str());
  }
  ImGui::PopFont();
  ImGui::SameLine();
  notes_cai().ui_toggle_button_cai(id_cai(), true);   // build 79
  // Save (FIXES D60): the same as the outline's Save (Ctrl+S); lit while there are unsaved
  // changes; a new mission opens "Save as".
  const bool  dirty   = doc.is_dirty_cai() || doc.file_cai().empty();
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  const float close_w = m_session.windows_cai() != nullptr ? ui_icon_button_width_cai(ICON_FA_TIMES) + spacing : 0.0f;   // build 79 fix3
  ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f) - close_w - ui_top_right_reserve_cai());   // FIXES D62
  if (ui_icon_button_cai("##save", ICON_FA_SAVE, theme::k_button, dirty, dirty))
    m_session.save_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(!dirty ? "Saved (no changes)" : (doc.file_cai().empty() ? "Save (a new mission: choose its folder)" : "Save (Ctrl+S)"));
  ui_close_button_cai(true);   // fix4: on the Save row, next to the window's minimize button
  ImGui::Separator();
}

// ---- forms -----------------------------------------------------------------------------

void inspector_panel_cai::ui_mission_info_cai(const form_ctx& ctx)
{
  ui_header_cai("Mission info", "");
  auto       e = ctx.mission.info;
  bool       ch = false;
  const auto w  = field_width_cai() * 1.5f;

  ui_label_cai("id", "The mission's id: lowercase letters, digits and _.");
  std::string id = e.id;
  if (ui_id_text_field_cai("##mid", id, field_width_cai()))
  {
    if (ops::is_valid_id_cai(id))
    {
      e.id = id;
      ch   = true;
    }
    else
      m_session.set_status_cai("Not a valid id: \"" + id + "\"", true);
  }
  ui_label_cai("title");
  ch |= ui_text_field_cai("##title", e.title, w, "e.g. Rescue at the river");
  ui_label_cai("written by");
  ch |= ui_opt_text_cai("##by", e.written_by, w, "your name");
  // build 42: a list (the map's ramps and targets use it), no more free text
  ui_label_cai("plane type", "The plane this mission is made for. The map uses it to suggest ramps that suit it.\n"
                             "Not set: the plane in X-Plane (or Settings > Force plane type) is used.");
  {
    std::string type = e.plane_type.value_or("");
    if (ui_plane_type_combo_cai("##plane", type, "(not set)", w))
    {
      if (type.empty())
        e.plane_type.reset();
      else
        e.plane_type = type;
      ch = true;
    }
  }
  ui_label_cai("difficulty");
  ch |= ui_opt_text_cai("##diff", e.difficulty, w, "e.g. easy, hard");
  ui_label_cai("estimated time", "Free text, for example \"30 min\".");
  ch |= ui_opt_text_cai("##est", e.estimate_time, w, "e.g. 30 min");
  ui_label_cai("image", "A file in the mission's images/ folder.");
  ch |= ui_opt_text_cai("##img", e.image, w, "none, e.g. cover.png");
  ui_label_cai("based on");
  ch |= ui_opt_text_cai("##based", e.based_on, w, "none, e.g. a real event");

  ui_section_title_cai("Start time");
  bool use_time = e.start_time.has_value();
  if (ImGui::Checkbox("Set the time when the mission starts", &use_time))
  {
    if (use_time)
    {
      mm::mission_info::start_time_info first_time;   // 112: by name (no missing-initializer warning)
      first_time.day_of_year = 172;
      first_time.hour        = 10;
      first_time.minute      = 0;
      e.start_time           = first_time;
    }
    else
      e.start_time.reset();
    ch = true;
  }
  if (e.start_time)
  {
    const float iw = 110.0f * ImGui::GetFontSize() / theme::k_body_font_size;
    ui_label_cai("day of year", "1 = 1 January, 172 = about 21 June.");
    ch |= ui_int_cai("##day", e.start_time->day_of_year, 1, 366, iw);
    ui_label_cai("hour (local)");
    ch |= ui_int_cai("##hour", e.start_time->hour, 0, 23, iw);
    ui_label_cai("minute");
    ch |= ui_int_cai("##min", e.start_time->minute, 0, 59, iw);
  }

  ui_section_title_cai("Notes for the pilot");
  ui_label_cai("weather");
  ch |= ui_opt_text_cai("##wx", e.weather_notes, w, "none");
  ui_label_cai("scenery");
  ch |= ui_opt_text_cai("##scn", e.scenery_notes, w, "none");

  if (ch)
    m_session.doc_cai().apply_cai("edit mission info", [&](mm::mission& x) { x.info = e; });
}

void inspector_panel_cai::ui_start_cai(const form_ctx& ctx)
{
  ui_header_cai("Start", "");
  auto e  = ctx.mission.start;
  bool ch = false;
  // build 37: the ICAO label is a button: find the airport the plane is at (xp_airports)
  {
    ImGui::AlignTextToFramePadding();
    const bool can_find = m_session.database != nullptr && !m_session.database->busy_cai();
    ImGui::BeginDisabled(!can_find);
    if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " ICAO"))   // build 48: not the finder's 🔍
    {
      const auto plane = ctx.sim.plane_cai();
      mx::db::xp_queries_cai q;
      std::optional<mx::db::xp_queries_cai::airport_at_result> hit;
      if (q.open_reader_cai(m_session.database->db_file_cai()))
        hit = q.airport_at_cai(plane.lat, plane.lon);
      m_icao_find_failed = !hit;
      if (hit)
      {
        e.icao = hit->row.icao;
        if (!hit->row.name.empty())
          e.name = hit->row.name;
        ch               = true;
        m_icao_find_note = fmt::format("Found {}{}", hit->row.icao, hit->how == 1 ? "" : (hit->how == 2 ? " (on a runway)" : " (nearby)"));
      }
      else
        m_icao_find_note = "Can't find an airport here. Enter it manually.";
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(can_find ? "The airport the plane is at now: find it (inside its boundary or on a runway), and fill in ICAO and name."
                              : "The airport database is not ready yet.");
    ImGui::SameLine(label_width_cai());
  }
  const bool start_icao_typed = ui_icao_field_cai("##icao", e.icao, field_width_cai(), "optional, e.g. KCHA");
  ch |= start_icao_typed;
  if (start_icao_typed && e.icao)
    ask_icao_move_cai(true, "", *e.icao, ctx.mission.start.lat, ctx.mission.start.lon, ctx.mission.start.icao);   // build 47
  // build 47 fix1: the ICAO finder
  if (const auto found = ui_icao_finder_cai("##find_start_icao", ctx.mission.start.lat, ctx.mission.start.lon))
  {
    e.icao = *found;
    ch     = true;
    ask_icao_move_cai(true, "", *found, ctx.mission.start.lat, ctx.mission.start.lon, ctx.mission.start.icao);
  }
  if (!m_icao_find_note.empty())
  {
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(m_icao_find_failed ? theme::k_warn_text : theme::k_saved_text, "%s", m_icao_find_note.c_str());
  }
  ui_label_cai("name");
  ch |= ui_opt_text_cai("##name", e.name, field_width_cai() * 1.5f, "shown to the pilot");
  ch |= ui_lat_lon_cai("##pos", e.lat, e.lon, &e.elev_ft, ctx);
  ui_label_cai("heading");
  ch |= ui_heading_cai("##hdg", e.heading_deg, ctx);
  ui_label_cai("cold and dark");
  ch |= ui_optional_bool_cai("##cd", e.cold_and_dark, "default (no)", "yes", "no", field_width_cai());
  if (ch)
    m_session.doc_cai().apply_cai("edit start", [&](mm::mission& x) { x.start = e; });
  ui_icao_move_popup_cai(ctx);   // build 47
}

void inspector_panel_cai::ui_briefer_cai(const form_ctx& ctx)
{
  ui_header_cai("Briefer", "");
  auto& doc = m_session.doc_cai();
  if (!ctx.mission.briefer)
  {
    ui_wrapped_text_cai("This mission has no briefer text.");
    if (ui_button_cai(ICON_FA_PLUS " Add a briefer"))
      doc.apply_cai("add briefer", [&](mm::mission& x) {
        x.briefer = mm::briefer_info{ mm::text_block{ mm::text_block::form::lines, { "Write the briefing here." }, {}, {} }, {} };
      });
    return;
  }
  auto e = *ctx.mission.briefer;
  if (ui_text_block_cai("##brief", e.text, "briefer.txt"))
    doc.apply_cai("edit briefer", [&](mm::mission& x) { x.briefer = e; });
  if (ui_button_cai(ICON_FA_TRASH " Remove the briefer"))
    doc.apply_cai("remove briefer", [&](mm::mission& x) { x.briefer.reset(); });
}

void inspector_panel_cai::ui_variables_cai(const form_ctx& ctx)
{
  ui_header_cai("Variables", "");
  auto& doc = m_session.doc_cai();
  ui_wrapped_text_cai("Variables hold values while the mission runs. \"set variable\" actions change them.");

  for (std::size_t i = 0; i < ctx.mission.variables.size(); ++i)
  {
    ImGui::PushID(static_cast<int>(i));
    auto              v      = ctx.mission.variables[i];
    const std::string old_id = v.id;
    std::string       id     = v.id;
    if (ui_id_text_field_cai("##vid", id, 140.0f * ImGui::GetFontSize() / theme::k_body_font_size))
    {
      bool done = false;
      if (ops::is_valid_id_cai(id))
        doc.apply_cai("rename variable", [&](mm::mission& x) { done = ops::rename_variable_cai(x, old_id, id); });
      if (!done)
        m_session.set_status_cai("Not a valid or a used id: \"" + id + "\"", true);
      ImGui::PopID();
      break;
    }
    ImGui::SameLine();
    if (ui_value_cai("##val", v.val))
      doc.apply_cai("edit variable", [&](mm::mission& x) {
        if (auto* p = by_id_cai(x.variables, old_id))
          *p = v;
      });
    ImGui::SameLine();
    if (ui_icon_button_cai("##del", ICON_FA_TRASH, theme::k_error))
    {
      doc.apply_cai("delete variable", [&](mm::mission& x) {
        x.variables.erase(std::remove_if(x.variables.begin(), x.variables.end(), [&](const mm::variable& y) { return y.id == old_id; }),
                          x.variables.end());
      });
      ImGui::PopID();
      break;
    }
    ImGui::PopID();
  }
  if (ui_button_cai(ICON_FA_PLUS " Add variable"))
    doc.apply_cai("add variable", [&](mm::mission& x) {
      std::set<std::string> used;
      for (const auto& v : x.variables)
        used.insert(v.id);
      x.variables.push_back({ ops::unique_id_cai("var", used), mm::value::make_bool(false) });
    });
}

void inspector_panel_cai::ui_scoring_cai(const form_ctx& ctx)
{
  ui_header_cai("Scoring", "");
  auto& doc = m_session.doc_cai();
  if (!ctx.mission.scoring)
  {
    ui_wrapped_text_cai("No scoring. Scoring rates how smooth the flight was (pitch, roll, g-force, center line).");
    if (ui_button_cai(ICON_FA_PLUS " Add scoring"))
      doc.apply_cai("add scoring", [&](mm::mission& x) { x.scoring = mm::scoring_info{}; });
    return;
  }
  auto e  = *ctx.mission.scoring;
  bool ch = false;
  auto lmbda_rule = [&](const char* name, std::optional<mm::score_rule>& rule) {
    ImGui::PushID(name);
    bool use = rule.has_value();
    if (ImGui::Checkbox(name, &use))
    {
      if (use)
        rule = mm::score_rule{};
      else
        rule.reset();
      ch = true;
    }
    if (rule)
    {
      ImGui::Indent();
      ch |= ui_score_band_cai("best", rule->best);
      ch |= ui_score_band_cai("good", rule->good);
      ch |= ui_score_band_cai("average", rule->average);
      ImGui::Unindent();
    }
    ImGui::PopID();
  };
  lmbda_rule("pitch (deg)", e.pitch_deg);
  lmbda_rule("roll (deg)", e.roll_deg);
  lmbda_rule("g-force", e.g_force);
  lmbda_rule("center line (m)", e.center_line_m);
  if (ch)
    doc.apply_cai("edit scoring", [&](mm::mission& x) { x.scoring = e; });
  ImGui::Spacing();
  if (ui_button_cai(ICON_FA_TRASH " Remove scoring"))
    doc.apply_cai("remove scoring", [&](mm::mission& x) { x.scoring.reset(); });
}

void inspector_panel_cai::ui_gps_cai(const form_ctx& ctx)
{
  ui_header_cai("GPS options", "");
  auto g  = ctx.mission.flight_plan.gps.value_or(mm::gps_options{});
  bool ch = false;
  ui_label_cai("add waypoints", "Add the legs' targets to the GPS.");
  ch |= ui_optional_bool_cai("##wp", g.add_waypoints, "default (no)", "yes", "no", field_width_cai());
  ui_label_cai("load to FMS", "Load the flight plan into the FMS when the mission starts.");
  ch |= ui_optional_bool_cai("##fms", g.auto_load_to_fms, "default (no)", "yes", "no", field_width_cai());
  if (ch)
    m_session.doc_cai().apply_cai("edit GPS options", [&](mm::mission& x) {
      const bool empty   = !g.add_waypoints && !g.auto_load_to_fms && g.comments.empty();
      x.flight_plan.gps  = empty ? std::nullopt : std::optional<mm::gps_options>(g);
    });
  // 102 fix2: how the legs are shown on the maps
  ImGui::Spacing();
  ui_header_cai("Legs on the map", "");
  const bool one_by_one = ctx.mission.flight_plan.legs_shown.value_or(mm::k_legs_shown_all) == mm::k_legs_shown_one_by_one;
  ui_label_cai("shown", "All: every leg from the start. One by one: each leg when it starts (legs done stay on the map). "
                        "A leg marked hidden stays hidden until a reveal_leg action, either way.");
  int choice = one_by_one ? 1 : 0;
  bool shown_changed = ImGui::RadioButton("All##legs_shown_all", &choice, 0);
  ImGui::SameLine();
  shown_changed |= ImGui::RadioButton("One by one##legs_shown_one", &choice, 1);
  if (shown_changed && (choice == 1) != one_by_one)
    m_session.doc_cai().apply_cai("edit legs on the map", [&](mm::mission& x) {
      x.flight_plan.legs_shown = choice == 1 ? std::optional<std::string>(mm::k_legs_shown_one_by_one) : std::nullopt;
    });
}

void inspector_panel_cai::ui_leg_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto* src = leg_in_cai(ctx.mission, ctx.leg);
  if (src == nullptr)
    return;
  ui_header_cai("Leg", src->title.value_or(src->id));
  const std::string leg_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(leg_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_leg_cai(x, leg_id, n);
      }))
  {
    doc.select_cai({ item_kind::leg, new_id, "", 0 });
    return;
  }

  auto e                   = *src;
  bool ch                  = false;
  bool target_task_changed = false;
  ui_label_cai("title");
  ch |= ui_opt_text_cai("##title", e.title, field_width_cai() * 1.5f, "shown to the pilot, e.g. To the accident");
  if (!e.title)
  {
    // fill in a suggested name (FIXES D37)
    ImGui::SameLine();
    const std::string suggested = designer_session_cai::suggested_leg_title_cai(ctx.mission, leg_id);
    if (ui_icon_button_cai("##fill_title", ICON_FA_MAGIC))
    {
      e.title = suggested;
      ch      = true;
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(("Fill in \"" + suggested + "\"").c_str());
  }
  ch |= ui_opt_text_block_cai("##desc", "description", e.description, leg_id + "_description.txt");
  bool hidden = e.hidden.value_or(false);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
  if (ImGui::Checkbox("hidden", &hidden))
  {
    e.hidden = hidden ? std::optional<bool>(true) : std::nullopt;
    ch       = true;
  }
  ImGui::SameLine();
  ui_help_marker_cai("A hidden leg is not shown to the pilot until a \"reveal leg\" action\n"
                     "or a \"go to leg\" action shows it (for example, a surprise rescue).\n"
                     "The first leg starts with the mission, so \"hidden\" does nothing there.");
  if (!ctx.mission.flight_plan.legs.empty() && ctx.mission.flight_plan.legs.front().id == leg_id)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "(ignored for the first leg)");
  }

  ui_section_title_cai("Target");
  // the leg's target is one of its tasks: its position comes from that task (FIXES D30)
  ui_label_cai("target task", "The task whose position is this leg's target (where the GPS points,\n"
                              "what \"target\" means for markers and instances).\n"
                              "(none): a leg without a place, for example tasks decided by a script.");
  {
    std::vector<std::string> task_ids;
    for (const auto& t : e.tasks)
      task_ids.push_back(t.id);
    if (ui_id_combo_cai("##ttask", e.target.task, task_ids, true, field_width_cai()))
    {
      ch                    = true;
      target_task_changed   = true;
    }
  }
  {
    // the target task's position, read only (it is edited in the task)
    mx::engine::mission_runner_cai probe(ctx.mission, ctx.sim);
    const auto                     pos = probe.leg_target_cai(leg_id);
    ui_label_cai("position");
    if (pos)
    {
      ImGui::TextColored(theme::k_text_dim, "%.6f, %.6f  (from task %s)", pos->lat, pos->lon, e.target.task.c_str());
      if (m_session.show_leg_on_map)   // build 32: the Map icon
      {
        ImGui::SameLine();
        if (ui_icon_button_cai("##leg_map", ICON_FA_MAP_MARKED_ALT))
          m_session.show_leg_on_map(leg_id);
        if (ImGui::IsItemHovered())
          ui_tooltip_cai("Show this leg on the map");
      }
      // build 48: the leg's target becomes the Start, and the leg goes
      ImGui::SameLine();
      if (ImGui::SmallButton(ICON_FA_PLANE_DEPARTURE " Convert to start"))
        ImGui::OpenPopup("##to_start");
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("The Start moves to this leg's target (with its ICAO and name), and this leg is deleted.");
      if (ImGui::BeginPopup("##to_start"))
      {
        const std::string where = e.target.icao ? " (" + *e.target.icao + ")" : std::string{};
        ImGui::TextUnformatted(fmt::format("The Start moves to {}'s target{}, and {} is deleted.", leg_id, where, leg_id).c_str());
        ImGui::TextColored(theme::k_text_dim, "The Start keeps its heading. Undo brings the leg back.");
        if (ui_button_cai(ICON_FA_CHECK " Convert"))
        {
          const std::string id = leg_id;   // the leg goes away
          doc.apply_cai("convert leg to start", [&](mm::mission& x) { mx::designer::ops::convert_leg_to_start_cai(x, id); });
          doc.select_cai({ item_kind::start, "", "", 0 });
          ImGui::CloseCurrentPopup();
          ImGui::EndPopup();
          return;   // the leg is gone: nothing more to draw for it
        }
        ImGui::SameLine();
        if (ui_button_cai("Cancel"))
          ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
      }
    }
    else
      ImGui::TextColored(theme::k_text_dim, "%s", e.target.has_task() ? "(the task has no position yet)" : "(none: a leg without a place)");
  }
  {
    // one marker at the target, by hand (FIXES D40); never twice
    const std::string why = mx::designer::ops::target_marker_problem_cai(ctx.mission, leg_id);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
    if (ui_button_cai(ICON_FA_FLAG " Add a marker at the target", ImVec2(0, 0), why.empty()))
      doc.apply_cai("add target marker", [&](mm::mission& x) { mx::designer::ops::add_target_marker_cai(x, leg_id); });
    if (!why.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(why.c_str());
  }
  ui_label_cai("name", "The target's name shown to the pilot (for example \"City hospital helipad\").\nNot used anywhere else.");
  ch |= ui_opt_text_cai("##tname", e.target.name, field_width_cai() * 1.5f, "shown to the pilot");
  ui_label_cai("ICAO", "Optional: the airport code when the target is at an airport (for example KCHA).\n"
                       "Shown to the pilot and used for the GPS waypoint.");
  const bool leg_icao_typed = ui_icao_field_cai("##ticao", e.target.icao, field_width_cai(), "optional, e.g. KCHA");
  ch |= leg_icao_typed;
  {
    const auto pos = mx::designer::ops::item_position_cai(ctx.mission, { item_kind::leg, leg_id, "", 0 });
    if (leg_icao_typed && e.target.icao)
      ask_icao_move_cai(false, leg_id, *e.target.icao, pos ? pos->first : 0.0, pos ? pos->second : 0.0, src->target.icao);   // build 47
    // build 47 fix1: the ICAO finder
    const double ref_lat = pos ? pos->first : ctx.mission.start.lat;
    const double ref_lon = pos ? pos->second : ctx.mission.start.lon;
    if (const auto found = ui_icao_finder_cai("##find_leg_icao", ref_lat, ref_lon))
    {
      e.target.icao = *found;
      ch            = true;
      ask_icao_move_cai(false, leg_id, *found, ref_lat, ref_lon, src->target.icao);
    }
  }
  if (!m_icao_unknown.empty())
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_warn_text, "%s", m_icao_unknown.c_str());
  }

  // the leg's tasks: click = select (FIXES D31)
  ui_section_title_cai("Tasks");
  for (const auto& t : e.tasks)
  {
    ImGui::PushID(t.id.c_str());
    const bool is_target = t.id == e.target.task;
    if (ImGui::Selectable(fmt::format("{}  {}{}", std::holds_alternative<mm::task_land_hover>(t.kind) ? ICON_FA_HELICOPTER : ICON_FA_MAP_MARKER_ALT,
                                      t.id, is_target ? "   (target)" : "").c_str()))
      doc.select_cai({ item_kind::task, leg_id, t.id, 0 });
    ImGui::PopID();
  }
  if (ui_button_cai(ICON_FA_PLUS " Add task"))
    ImGui::OpenPopup("##add_task");
  if (ImGui::BeginPopup("##add_task"))
  {
    const auto plane = ctx.sim.plane_cai();
    if (ImGui::MenuItem(ICON_FA_MAP_MARKER_ALT "  location: be inside an area"))
    {
      doc.apply_cai("add task", [&](mm::mission& x) {
        doc.select_cai({ item_kind::task, leg_id, mx::designer::ops::add_task_cai(x, leg_id, mx::designer::ops::new_task_kind::location, plane), 0 });
      });
      ImGui::EndPopup();
      return;
    }
    if (ImGui::MenuItem(ICON_FA_HELICOPTER "  land or hover"))
    {
      doc.apply_cai("add task", [&](mm::mission& x) {
        doc.select_cai({ item_kind::task, leg_id, mx::designer::ops::add_task_cai(x, leg_id, mx::designer::ops::new_task_kind::land_hover, plane), 0 });
      });
      ImGui::EndPopup();
      return;
    }
    ImGui::EndPopup();
  }

  ui_section_title_cai("Rules");
  ui_label_cai("time limit", "Empty = no time limit. When the time is up the leg fails.");
  ch |= ui_number_field_cai("##tl", e.time_limit_sec, "sec", 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "none");
  ch |= ui_success_cai("##succ", e.success, e);

  if (ui_collapsing_header_cai(fmt::format("When the leg starts ({})###on_start", e.on_start.size()).c_str()))
    ch |= ui_actions_cai("##on_start", e.on_start, ctx);
  if (ui_collapsing_header_cai(fmt::format("When the leg succeeds ({})###on_success", e.on_success.size()).c_str()))
    ch |= ui_actions_cai("##on_success", e.on_success, ctx);
  if (ui_collapsing_header_cai(fmt::format("When the leg fails ({})###on_fail", e.on_fail.size()).c_str()))
    ch |= ui_actions_cai("##on_fail", e.on_fail, ctx);

  if (ch)
    doc.apply_cai("edit leg " + leg_id, [&](mm::mission& x) {
      if (auto* p = leg_in_cai(x, leg_id))
        *p = e;
      if (target_task_changed)
        m_session.after_target_change_cai(x, leg_id);   // the opt-in auto marker
    });
  ui_icao_move_popup_cai(ctx);   // build 47
}

// fix1: puts the ICAO back as it was before the popup (Cancel, or the popup closed)
void inspector_panel_cai::revert_icao_cai()
{
  if (!m_icao_move)
    return;
  const auto mv = *m_icao_move;
  m_session.doc_cai().apply_cai("ICAO back", [&](mm::mission& x) {
    if (mv.is_start)
      x.start.icao = mv.old_icao;
    else
      for (auto& l : x.flight_plan.legs)
        if (l.id == mv.leg)
          l.target.icao = mv.old_icao;
  });
}

// fix1: a 🔍 next to an ICAO field: search by ICAO or name, nearest first. Returns the ICAO picked.
std::optional<std::string> inspector_panel_cai::ui_icao_finder_cai(const char* id, double ref_lat, double ref_lon)
{
  std::optional<std::string> out;
  ImGui::SameLine();
  ImGui::PushID(id);
  const bool can = m_session.database != nullptr && !m_session.database->busy_cai();
  ImGui::BeginDisabled(!can);
  if (ui_icon_button_cai("##find", ICON_FA_SEARCH))
  {
    m_finder_text.clear();
    m_finder_rows.clear();
    ImGui::OpenPopup("##icao_finder");
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(can ? "Find an airport by ICAO or name (nearest first)" : "The airport database is not ready yet");
  ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 22.0f, 0.0f), ImVec2(ImGui::GetFontSize() * 34.0f, ImGui::GetFontSize() * 24.0f));
  if (ImGui::BeginPopup("##icao_finder"))
  {
    if (ImGui::IsWindowAppearing())
      ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##text", ICON_FA_SEARCH " ICAO or name", &m_finder_text))
    {
      m_finder_rows.clear();
      mx::db::xp_queries_cai q;
      if (m_finder_text.size() >= 2 && q.open_reader_cai(m_session.database->db_file_cai()))
      {
        m_finder_rows = q.airports_search_cai(m_finder_text, k_icao_finder_rows);
        // nearest first (to the start / the leg's target)
        std::stable_sort(m_finder_rows.begin(), m_finder_rows.end(), [&](const mx::db::airport_row& x, const mx::db::airport_row& y) {
          return mx::db::sql_distance_cai(ref_lat, ref_lon, x.lat, x.lon, 3440.065) < mx::db::sql_distance_cai(ref_lat, ref_lon, y.lat, y.lon, 3440.065);
        });
      }
    }
    if (m_finder_text.size() < 2)
      ImGui::TextColored(theme::k_text_dim, "Type 2 letters or more");
    else if (m_finder_rows.empty())
      ImGui::TextColored(theme::k_warn_text, "No airport found");
    for (const auto& a : m_finder_rows)
    {
      const double nm = mx::db::sql_distance_cai(ref_lat, ref_lon, a.lat, a.lon, 3440.065);
      if (ImGui::Selectable(fmt::format("{}  {}  ({}{:.0f} nm)##{}", a.icao, a.name, a.country.empty() ? "" : a.country + ", ", nm, a.id).c_str()))
      {
        out = a.icao;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return out;
}

// ---- build 47: a typed ICAO can move the start / the leg's target to that airport ------

void inspector_panel_cai::ask_icao_move_cai(bool is_start, const std::string& leg_id, const std::string& icao, double cur_lat, double cur_lon,
                                            std::optional<std::string> old_icao)
{
  m_icao_unknown.clear();
  if (m_session.database == nullptr || m_session.database->busy_cai())
    return;
  mx::db::xp_queries_cai q;
  if (!q.open_reader_cai(m_session.database->db_file_cai()))
    return;
  const auto ap = q.airport_by_icao_cai(icao);
  if (!ap)
  {
    m_icao_unknown = "Unknown ICAO (kept as text)";
    return;
  }
  // already there: nothing to ask
  if (mx::db::sql_distance_cai(cur_lat, cur_lon, ap->lat, ap->lon, 6371000.0) <= k_icao_same_place_m)
    return;
  icao_move m;
  m.is_start = is_start;
  m.leg      = leg_id;
  m.row      = *ap;
  m.runways  = q.runways_cai(ap->id);
  m.ramps    = q.ramps_cai(ap->id);
  m.boundary = q.boundary_cai(ap->id);
  m.old_icao = std::move(old_icao);
  m_icao_move    = std::move(m);
  m_icao_popup   = true;
}

void inspector_panel_cai::ui_icao_move_popup_cai(const form_ctx& ctx)
{
  if (m_icao_popup)
  {
    ImGui::OpenPopup("##icao_move");
    m_icao_popup = false;
  }
  if (!ImGui::BeginPopup("##icao_move"))
  {
    // fix1: closed without a choice (Esc, a click outside): the old ICAO comes back
    if (m_icao_move)
    {
      revert_icao_cai();
      m_icao_move.reset();
    }
    return;
  }
  if (!m_icao_move)
  {
    ImGui::EndPopup();
    return;
  }
  auto&       doc = m_session.doc_cai();
  const auto& mv  = *m_icao_move;
  const auto& a   = mv.row;
  const auto  ptype = mx::map::effective_plane_type_cai(ctx.mission.info.plane_type.value_or(""), m_session.settings_cai().forced_plane_type,
                                                       m_session.sim_cai().plane_type_guess_cai());
  bool done = false;
  if (mv.is_start)
  {
    ImGui::Text("Move the start to %s - %s?", a.icao.c_str(), a.name.c_str());
    const auto choices = mx::map::start_choices_cai(mv.ramps, mv.runways, ptype.category);
    ImGui::BeginDisabled(choices.empty());
    if (ImGui::Button(ICON_FA_PLANE " The suggested ramp or runway"))
    {
      const auto& c = choices.front();
      doc.apply_cai("start at " + a.icao, [&](mm::mission& x) {
        mx::designer::ops::move_item_to_cai(x, { item_kind::start, "", "", 0 }, c.lat, c.lon, c.heading_deg, a.icao, a.name);
      });
      m_session.set_status_cai(fmt::format("Start: {}, {} ({:.8f}, {:.8f})", a.icao, c.label, c.lat, c.lon), false);
      done = true;
    }
    ImGui::EndDisabled();
    if (!choices.empty() && ImGui::IsItemHovered())
      ui_tooltip_cai((choices.front().label + " (for " + mx::db::plane_category_text_cai(ptype.category) + ")").c_str());
  }
  else
  {
    ImGui::Text("Move %s's target to %s - %s?", mv.leg.c_str(), a.icao.c_str(), a.name.c_str());
    auto lmbda_apply = [&](const airport_target& t) {
      auto              copy    = doc.mission_cai();
      const std::string problem = mx::designer::ops::set_leg_target_area_cai(copy, mv.leg, t.area, a.icao, a.name);
      if (!problem.empty())
      {
        m_session.set_status_cai("Not moved: " + problem, true);
        return;
      }
      doc.apply_cai("target at " + a.icao, [&](mm::mission& x) {
        mx::designer::ops::set_leg_target_area_cai(x, mv.leg, t.area, a.icao, a.name);
        m_session.after_target_change_cai(x, mv.leg);
      });
      m_session.set_status_cai("Target of " + mv.leg + ": " + a.icao + ", " + t.what, false);
    };
    if (ImGui::Button(ICON_FA_PLANE_ARRIVAL " Land at the airport"))
    {
      lmbda_apply(land_target_cai(a, mv.boundary, mv.runways, mv.ramps));
      done = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_DICE " Park at a ramp"))
    {
      lmbda_apply(park_target_cai(a, mv.runways, mv.ramps, ptype.category, m_rng));
      done = true;
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel"))   // fix1: the old ICAO comes back
  {
    revert_icao_cai();
    done = true;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Nothing moves, and the ICAO goes back to what it was");
  if (done)
  {
    m_icao_move.reset();
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

void inspector_panel_cai::ui_task_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = task_in_cai(ctx.mission, sel.leg, sel.id);
  if (src == nullptr)
    return;
  ui_header_cai("Task", src->id);
  const std::string leg_id  = sel.leg;
  const std::string task_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(task_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_task_cai(x, leg_id, task_id, n);
      }))
  {
    doc.select_cai({ item_kind::task, leg_id, new_id, 0 });
    return;
  }

  auto e  = *src;
  bool ch = false;
  ui_label_cai("mandatory", "Mandatory tasks must be done for the leg to succeed\n(unless the leg has its own success rule).");
  ch |= ui_mandatory_cai(e.mandatory);

  // depends on: the other tasks of the leg
  ui_label_cai("depends on", "This task only counts after these tasks are done.");
  ImGui::BeginGroup();
  bool any_other = false;
  for (const auto& other : task_ids_of_cai(ctx.mission, leg_id))
  {
    if (other == task_id)
      continue;
    any_other = true;
    bool on   = std::find(e.depends_on.begin(), e.depends_on.end(), other) != e.depends_on.end();
    if (ImGui::Checkbox(other.c_str(), &on))
    {
      if (on)
        e.depends_on.push_back(other);
      else
        e.depends_on.erase(std::remove(e.depends_on.begin(), e.depends_on.end(), other), e.depends_on.end());
      ch = true;
    }
  }
  if (!any_other)
    ImGui::TextColored(theme::k_text_dim, "(no other tasks in this leg)");
  ImGui::EndGroup();

  // the type
  const char* types[] = { "location: be inside an area", "land or hover at the target" };
  int         type    = std::holds_alternative<mm::task_location>(e.kind) ? 0 : 1;
  ui_label_cai("type");
  ImGui::SetNextItemWidth(field_width_cai() * 1.4f);
  if (ImGui::Combo("##type", &type, types, 2))
  {
    // keep the position when the type changes (a circle's center <-> land / hover "at")
    std::optional<mm::center_ref> where;
    if (const auto* old_loc = std::get_if<mm::task_location>(&e.kind))
    {
      if (const auto* oc = std::get_if<mm::area_circle>(&old_loc->where.shape))
        where = oc->center;
    }
    else if (const auto* old_lh = std::get_if<mm::task_land_hover>(&e.kind))
      where = old_lh->at;
    if (!where || where->is_own_target())
    {
      where     = mm::center_ref{};
      where->at = mm::point{ std::round(ctx.sim.plane_cai().lat * 1e6) / 1e6, std::round(ctx.sim.plane_cai().lon * 1e6) / 1e6, {}, {} };
    }
    if (type == 0)
    {
      mm::task_location loc;
      mm::area_circle   c;
      c.center        = where;
      c.radius_m      = 50.0;
      loc.where.shape = c;
      e.kind          = loc;
    }
    else
    {
      mm::task_land_hover lh;
      lh.at  = *where;
      e.kind = lh;
    }
    ch = true;
  }

  if (auto* loc = std::get_if<mm::task_location>(&e.kind))
  {
    ui_label_cai("who");
    ch |= ui_subject_cai("##subj", loc->subject);
    ui_label_cai("hold", "Stay inside for this long. Empty = done at once.");
    ch |= ui_number_field_cai("##hold", loc->hold_sec, "sec", 110.0f * ImGui::GetFontSize() / theme::k_body_font_size, "0 = at once");
    {
      // build 36: the leg's marker at this task: add it, move it here (its object and height
      // stay), or say it is here already
      namespace ops    = mx::designer::ops;
      const auto state = ops::task_marker_state_cai(ctx.mission, leg_id, task_id);
      const char* text = state == ops::task_marker_state::can_move       ? ICON_FA_FLAG " Move the leg's marker here"
                         : state == ops::task_marker_state::already_here ? ICON_FA_FLAG " The marker is at this task"
                                                                         : ICON_FA_FLAG " Add a marker at this task";
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
      const bool enabled = state == ops::task_marker_state::can_add || state == ops::task_marker_state::can_move;
      if (ui_button_cai(text, ImVec2(0, 0), enabled))
        doc.apply_cai(state == ops::task_marker_state::can_move ? "move marker" : "add marker",
                      [&](mm::mission& x) { ops::place_task_marker_cai(x, leg_id, task_id); });
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(state == ops::task_marker_state::can_move
                         ? "The leg already has a marker: it moves to this task's center. Its 3D object and height stay as they are."
                         : "A marker (v3's land_hover01 from the random pack) at this task's center.");
    }
    ui_section_title_cai("Area");
    ch |= ui_area_cai("##area", loc->where, ctx, false, &loc->on_ground);   // "on ground" is drawn in the area (build 34)
  }
  else if (auto* lh = std::get_if<mm::task_land_hover>(&e.kind))
  {
    ui_label_cai("where", "Where to land or hover: its own position (a point, another leg's target,\n"
                          "a task's area center or a trigger's area center), with an optional offset.");
    ImGui::NewLine();
    ch |= ui_center_ref_cai("##lhat", lh->at, ctx, false, false);
    const double land_shown = lh->land && lh->land->radius_m ? *lh->land->radius_m : mm::k_default_land_radius_m;
    if (mm::hover_allowed_cai(*lh))
      ui_wrapped_text_cai(fmt::format("Done when the plane hovers within {:.0f} m of this position, or lands within {:.0f} m of it.",
                                      lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : mm::k_default_hover_radius_m, land_shown));
    else
      ui_wrapped_text_cai(fmt::format("Done when the plane lands within {:.0f} m of this position (no hover).", land_shown));
    // 102 fix7: landing only (a hover does not count)
    bool land_only = !mm::hover_allowed_cai(*lh);
    if (ImGui::Checkbox("Landing only (no hover)", &land_only))
    {
      if (!lh->hover)
        lh->hover = mm::hover_rule{};
      lh->hover->allowed = land_only ? std::optional<bool>(false) : std::nullopt;
      ch = true;
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("On: only a landing finishes this task. Off: a hover in the small area does too.");
    bool use_hover = lh->hover.has_value();
    if (ImGui::Checkbox("Change the hover rule", &use_hover))
    {
      if (use_hover)
        lh->hover = mm::hover_rule{};
      else
        lh->hover.reset();
      ch = true;
    }
    if (lh->hover && mm::hover_allowed_cai(*lh))
    {
      ImGui::Indent();
      ui_label_cai("radius");
      ch |= ui_length_field_cai("##hr", lh->hover->radius_m, length_unit::m, ctx.units, 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "40");
      ch |= ui_range_ft_cai("##hagl", "height above ground", lh->hover->agl_ft, ctx);
      ui_label_cai("hold");
      ch |= ui_number_field_cai("##hh", lh->hover->hold_sec, "sec", 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "10");
      ImGui::Unindent();
    }
    bool use_land = lh->land.has_value();
    if (ImGui::Checkbox("Change the landing rule", &use_land))
    {
      if (use_land)
        lh->land = mm::land_rule{};
      else
        lh->land.reset();
      ch = true;
    }
    if (lh->land)
    {
      ImGui::Indent();
      ui_label_cai("radius");
      ch |= ui_length_field_cai("##lr", lh->land->radius_m, length_unit::m, ctx.units, 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "500");
      ui_label_cai("hold");
      ch |= ui_number_field_cai("##lh", lh->land->hold_sec, "sec", 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "5");
      ImGui::Unindent();
    }
    // build 47: the rings can be turned off (the center marker stays)
    bool rings = lh->rings.value_or(true);
    if (ImGui::Checkbox("Ring markers around the areas", &rings))
    {
      if (rings)
        lh->rings.reset();   // the default
      else
        lh->rings = false;
      ch = true;
    }
    ImGui::SameLine();
    ui_help_marker_cai("A ring at the landing radius (24 markers, 36 above 800 m) and one at the hover radius (4),\n"
                       "using the \"ring_marker\" object (land_hover01). The center marker is always shown.");
  }

  if (ch)
    doc.apply_cai("edit task " + task_id, [&](mm::mission& x) {
      if (auto* p = task_in_cai(x, leg_id, task_id))
        *p = e;
    });
}

// build 89: how long a leg's object or marker stays ("" = the default is kept in the file as
// nothing). True when it changed.
static bool ui_keep_cai(std::optional<mm::item_keep>& keep, mm::item_keep fallback)
{
  const char* labels[] = { "until the mission ends", "while this leg runs" };
  int         current  = keep.value_or(fallback) == mm::item_keep::mission ? 0 : 1;
  const int   fallback_index = fallback == mm::item_keep::mission ? 0 : 1;
  ui_label_cai("stays", "Once its leg started: until the mission ends, or only while the leg runs.");
  ImGui::SetNextItemWidth(field_width_cai());
  const std::string preview = fmt::format("{}{}", labels[current], current == fallback_index ? " (default)" : "");
  bool changed = false;
  if (ImGui::BeginCombo("##keep", preview.c_str()))
  {
    for (int index = 0; index < 2; ++index)
    {
      const std::string text = fmt::format("{}{}", labels[index], index == fallback_index ? " (default)" : "");
      if (ImGui::Selectable(text.c_str(), index == current) && index != current)
      {
        // the default is written as nothing
        keep    = index == fallback_index ? std::nullopt : std::optional<mm::item_keep>(index == 0 ? mm::item_keep::mission : mm::item_keep::leg);
        changed = true;
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

void inspector_panel_cai::ui_marker_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = marker_in_cai(ctx.mission, sel.leg, sel.index);
  if (src == nullptr)
    return;
  ui_header_cai("Marker", fmt::format("{} #{}", sel.leg, sel.index + 1));
  ImGui::TextColored(theme::k_text_dim, "A guide for the pilot from its leg's start; the pilot can hide all markers.");
  const std::string leg_id = sel.leg;
  const std::size_t index  = sel.index;
  auto              e      = *src;
  bool              ch     = false;

  const char* kinds[] = { "one marker", "a ring of markers" };
  int         kind    = std::holds_alternative<mm::marker_single>(e.kind) ? 0 : 1;
  ui_label_cai("kind");
  ImGui::SetNextItemWidth(field_width_cai());
  if (ImGui::Combo("##kind", &kind, kinds, 2))
  {
    const std::string obj = std::visit([](const auto& k) { return k.object; }, e.kind);
    if (kind == 0)
      e.kind = mm::marker_single{ obj, mm::center_ref{}, std::nullopt };
    else
      e.kind = mm::marker_ring{ obj, std::nullopt, 100.0, 12, std::nullopt };
    ch = true;
  }

  auto lmbda_object = [&](std::string& object) {
    ui_label_cai("3D object");
    ch |= ui_id_combo_cai("##obj", object, object_ids_of_cai(ctx.mission), false, field_width_cai());
  };
  if (auto* s = std::get_if<mm::marker_single>(&e.kind))
  {
    lmbda_object(s->object);
    ch |= ui_center_ref_cai("##at", s->at, ctx, true, true, false);
    ch |= ui_object_height_cai("##height", s->at, s->above_ground_ft, ctx);
  }
  else if (auto* r = std::get_if<mm::marker_ring>(&e.kind))
  {
    lmbda_object(r->object);
    ch |= ui_opt_center_ref_cai("##center", r->center, ctx, true, false);
    ui_label_cai("radius");
    ch |= ui_length_field_cai("##rad", r->radius_m, length_unit::m, ctx.units, 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "100");
    ui_label_cai("count", "How many markers in the ring (4 to 72).");
    ch |= ui_int_cai("##count", r->count, mm::k_marker_ring_count_low, mm::k_marker_ring_count_high, 110.0f * ImGui::GetFontSize() / theme::k_body_font_size);
    ui_label_cai("above ground");
    ch |= ui_length_field_cai("##agl", r->above_ground_ft, length_unit::ft, ctx.units, 90.0f * ImGui::GetFontSize() / theme::k_body_font_size, "0 = on the ground");
  }
  // build 89: a single marker stays until the mission ends by default, a ring goes with its leg
  ch |= ui_keep_cai(e.keep, std::holds_alternative<mm::marker_single>(e.kind) ? mm::item_keep::mission : mm::item_keep::leg);
  if (ch)
    doc.apply_cai("edit marker", [&](mm::mission& x) {
      if (auto* p = marker_in_cai(x, leg_id, index))
        *p = e;
    });
}

void inspector_panel_cai::ui_instance_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = instance_in_cai(ctx.mission, sel.leg, sel.id);
  if (src == nullptr)
    return;
  ui_header_cai(sel.leg.empty() ? "Scenery instance (whole mission)" : "Scenery instance", src->id);
  ImGui::TextColored(theme::k_text_dim, "Scenery (tents, cars, people): shown %s.",
                     sel.leg.empty() ? "while the mission runs" : "from its leg's start; by default it stays until the mission ends");
  const std::string leg_id  = sel.leg;
  const std::string inst_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(inst_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_instance_cai(x, leg_id, inst_id, n);
      }))
  {
    doc.select_cai({ item_kind::instance, leg_id, new_id, 0 });
    return;
  }

  auto e  = *src;
  bool ch = false;
  ui_label_cai("3D object");
  ch |= ui_id_combo_cai("##obj", e.object, object_ids_of_cai(ctx.mission), false, field_width_cai());
  ch |= ui_center_ref_cai("##at", e.at, ctx, !leg_id.empty(), true, false);
  ui_label_cai("heading");
  ch |= ui_heading_cai("##hdg", e.heading_deg, ctx);
  ImGui::SameLine();
  const char* froms[] = { "from north", "from the plane's heading" };
  int         from    = e.heading_from.value_or(mm::bearing_ref::north) == mm::bearing_ref::north ? 0 : 1;
  ImGui::SetNextItemWidth(170.0f * ImGui::GetFontSize() / theme::k_body_font_size);
  if (ImGui::Combo("##hfrom", &from, froms, 2))
  {
    e.heading_from = from == 0 ? std::nullopt : std::optional<mm::bearing_ref>(mm::bearing_ref::plane_heading);
    ch             = true;
  }
  const float w = 80.0f * ImGui::GetFontSize() / theme::k_body_font_size;
  ui_label_cai("pitch, roll");
  ch |= ui_number_field_cai("##pitch", e.pitch_deg, "", w, "0");
  ImGui::SameLine();
  ch |= ui_number_field_cai("##roll", e.roll_deg, "deg", w, "0");
  ch |= ui_object_height_cai("##height", e.at, e.above_ground_ft, ctx);
  {
    // the inherited value: the object's, else the default (FIXES E1)
    const auto* obj  = by_id_cai(ctx.mission.objects, e.object);
    const auto  hint = obj != nullptr && obj->show_distance_m ? show_distance_hint_cai(*obj->show_distance_m, "the object's")
                                                              : show_distance_hint_cai(mm::k_default_show_distance_m, "default");
    ch |= ui_show_distance_cai("##show", e.show_distance_m, hint);
  }
  if (!leg_id.empty())   // build 89: a leg's object: until the mission ends (default) or while its leg runs
    ch |= ui_keep_cai(e.keep, mm::item_keep::mission);
  if (ch)
    doc.apply_cai("edit instance " + inst_id, [&](mm::mission& x) {
      if (auto* p = instance_in_cai(x, leg_id, inst_id))
        *p = e;
    });
}

void inspector_panel_cai::ui_trigger_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = by_id_cai(ctx.mission.triggers, sel.id);
  if (src == nullptr)
    return;
  ui_header_cai("Trigger", src->id);
  const std::string trig_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(trig_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_trigger_cai(x, trig_id, n);
      }))
  {
    doc.select_cai({ item_kind::trigger, "", new_id, 0 });
    return;
  }

  auto e  = *src;
  bool ch = false;
  ui_label_cai("who");
  ch |= ui_subject_cai("##subj", e.when.subject);
  bool repeat = e.repeat.value_or(false);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
  if (ImGui::Checkbox("repeat", &repeat))
  {
    e.repeat = repeat ? std::optional<bool>(true) : std::nullopt;
    ch       = true;
  }
  ImGui::SameLine();
  ui_help_marker_cai("Off: fires once. On: fires again each time the plane enters the area.");

  ui_label_cai("active in legs", "None checked = active in every leg.");
  ImGui::BeginGroup();
  for (const auto& l : leg_ids_of_cai(ctx.mission))
  {
    bool on = std::find(e.active_in_legs.begin(), e.active_in_legs.end(), l) != e.active_in_legs.end();
    if (ImGui::Checkbox(l.c_str(), &on))
    {
      if (on)
        e.active_in_legs.push_back(l);
      else
        e.active_in_legs.erase(std::remove(e.active_in_legs.begin(), e.active_in_legs.end(), l), e.active_in_legs.end());
      ch = true;
    }
  }
  ImGui::EndGroup();

  ui_section_title_cai("Area");
  ch |= ui_area_cai("##area", e.when.where, ctx, true, &e.when.on_ground);   // "on ground" is drawn in the area (build 34)
  ui_section_title_cai("Actions");
  ch |= ui_actions_cai("##acts", e.actions, ctx);

  if (ch)
    doc.apply_cai("edit trigger " + trig_id, [&](mm::mission& x) {
      if (auto* p = by_id_cai(x.triggers, trig_id))
        *p = e;
    });
}

void inspector_panel_cai::ui_message_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = by_id_cai(ctx.mission.messages, sel.id);
  if (src == nullptr)
    return;
  ui_header_cai("Message", src->id);
  const std::string msg_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(msg_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_message_cai(x, msg_id, n);
      }))
  {
    doc.select_cai({ item_kind::message, "", new_id, 0 });
    return;
  }

  auto e  = *src;
  bool ch = false;
  // order: id, who speaks (label + colour), the text, the sound
  ui_label_cai("label", "Who speaks, shown before the text (for example \"Tower\").");
  ch |= ui_opt_text_cai("##lbl", e.label, field_width_cai(), "none, e.g. Tower");
  ui_label_cai("label color", "The colour of the label in the Mission window. Click to pick one of 20.");
  ch |= ui_label_color_cai("##lc", e.label_color);
  ch |= ui_text_block_cai("##text", e.text, msg_id + ".txt");
  ui_label_cai("sound", "A file in the mission's sound/ folder (.wav, .mp3 or .ogg).");
  ch |= ui_opt_text_cai("##snd", e.sound, field_width_cai() * 1.5f, "none, e.g. call.wav");
  ui_section_title_cai("When the message ends");
  ch |= ui_actions_cai("##end", e.on_end, ctx);
  if (ch)
    doc.apply_cai("edit message " + msg_id, [&](mm::mission& x) {
      if (auto* p = by_id_cai(x.messages, msg_id))
        *p = e;
    });
}

void inspector_panel_cai::ui_object_cai(const form_ctx& ctx)
{
  auto&       doc = m_session.doc_cai();
  const auto& sel = doc.selected_cai();
  const auto* src = by_id_cai(ctx.mission.objects, sel.id);
  if (src == nullptr)
    return;
  ui_header_cai("3D object", src->id);
  const std::string obj_id = src->id;
  std::string       new_id;
  if (ui_id_field_cai(obj_id, "id", [&](mm::mission& x, const std::string& n) {
        new_id = n;
        return ops::rename_object_cai(x, obj_id, n);
      }))
  {
    doc.select_cai({ item_kind::object, "", new_id, 0 });
    return;
  }
  auto e = *src;
  ui_label_cai("file", "Where the plugin looks, in this order:\n"
                       "  1. a virtual path: X-Plane's library (for example lib/airport/...)\n"
                       "  2. the mission's obj/ folder (for example tent.obj or tents/big.obj)\n"
                       "  3. a physical path, relative to the mission folder (for example ../shared/tent.obj)\n"
                       "A full path (C:/... or /home/...) works too, but gives a warning:\n"
                       "it breaks when the mission is shared.");
  const bool can_browse = m_session.windows_cai() != nullptr && m_session.windows_cai()->has_cai(designer_session_cai::k_object_browser_id);
  const bool edited     = ui_text_field_cai("##file", e.file, can_browse ? -(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x) : -1.0f, "virtual path or file .obj");
  if (can_browse)
  {
    ImGui::SameLine();
    if (ui_icon_button_cai("##browse_obj", ICON_FA_SEARCH))
      m_session.windows_cai()->set_open_cai(designer_session_cai::k_object_browser_id, true);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Browse X-Plane's libraries and Custom Scenery for a 3D object (.obj)");
  }
  // every instance and marker of this object is shown within this (FIXES E1)
  const bool show_changed = ui_show_distance_cai("##show", e.show_distance_m, show_distance_hint_cai(mm::k_default_show_distance_m, "default"));
  if (edited || show_changed)
    doc.apply_cai("edit 3D object " + obj_id, [&](mm::mission& x) {
      if (auto* p = by_id_cai(x.objects, obj_id))
        *p = e;
    });
}

void inspector_panel_cai::ui_end_mission_cai(const form_ctx& ctx)
{
  ui_header_cai("End screens", "");
  auto e  = ctx.mission.end_mission.value_or(mm::end_mission_info{});
  bool ch = false;
  ch |= ui_end_screen_cai("Success screen", "success", e.success);
  ch |= ui_end_screen_cai("Fail screen", "fail", e.fail);
  if (ch)
    m_session.doc_cai().apply_cai("edit end screens", [&](mm::mission& x) {
      const bool empty = !e.success && !e.fail && e.comments.empty();
      x.end_mission    = empty ? std::nullopt : std::optional<mm::end_mission_info>(e);
    });
}

} // namespace mx::ui
