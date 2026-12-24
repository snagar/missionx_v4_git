// =====================================================================================
// ui/designer/inspector_parts.cpp
// Developer: Snagar.Dev
//
// Role:
//   The inspector's editors (see inspector_parts.hpp).
//
// Notes:
//   - Text that is typed is committed when the field loses focus (like ui/common/fields),
//     so one typed value = one undo step.
//   - Combo boxes, check boxes and buttons commit at once.
//   - Recursive editors (success rules) push the child index as the ImGui id.
// =====================================================================================

#include "ui/designer/inspector_parts.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <variant>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>   // GetActiveID: refresh a field only while it is not being edited
#include <misc/cpp/imgui_stdlib.h>

#include "core/mission/defaults.hpp"
#include "core/util/position_text.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fields.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{
namespace
{

namespace mm = mx::mission;

constexpr double k_ft_per_m = 3.280839895;



// The scale for the current text size (1.0 at the normal size).
float scale_cai()
{
  return ImGui::GetFontSize() / theme::k_body_font_size;
}

// A small icon button with a tooltip.
bool ui_small_button_cai(const char* id, const char* icon, const char* tip, const ImVec4& color = theme::k_button)
{
  const bool pressed = ui_icon_button_cai(id, icon, color);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(tip);
  return pressed;
}

// A multi-line text that commits when it loses focus.
bool committed_multiline_cai(const char* id, const std::string& shown, const ImVec2& size, std::string& out)
{
  static std::map<ImGuiID, std::string> buffers;
  const ImGuiID                         key = ImGui::GetID(id);
  auto&                                 buf = buffers[key];
  if (ImGui::GetActiveID() != key)
    buf = shown;
  ImGui::InputTextMultiline(id, &buf, size);
  if (ImGui::IsItemDeactivatedAfterEdit())
  {
    out = buf;
    return true;
  }
  return false;
}

// "a\nb" -> {"a","b"}.
std::vector<std::string> split_lines_cai(const std::string& text)
{
  std::vector<std::string> out;
  std::istringstream       in(text);
  std::string              line;
  while (std::getline(in, line))
    out.push_back(line);
  if (out.empty())
    out.emplace_back();
  return out;
}

std::string join_lines_cai(const std::vector<std::string>& lines)
{
  std::string out;
  for (std::size_t i = 0; i < lines.size(); ++i)
    out += (i == 0 ? "" : "\n") + lines[i];
  return out;
}

// A point at the plane or the camera.
mm::point point_from_sim_cai(const mx::sim::sim_interface_cai& sim, bool camera)
{
  mm::point p;
  if (camera)
  {
    const auto c = sim.camera_cai();
    p.lat        = c.lat;
    p.lon        = c.lon;
  }
  else
  {
    const auto pl = sim.plane_cai();
    p.lat         = pl.lat;
    p.lon         = pl.lon;
  }
  return p;
}

// Rounds to 6 digits after the dot (about 0.1 m), so the file stays readable.
double round6_cai(double v)
{
  return std::round(v * 1e6) / 1e6;
}

// build 40: a position picked on the map keeps the map's 8 decimals
double round_coord_cai(double v)
{
  return std::round(v * 1e8) / 1e8;
}

// The success rule editor, one node (recursive).
bool ui_success_node_cai(mm::success_expr& e, const std::vector<std::string>& tasks, int depth, bool& remove_me)
{
  bool        changed = false;
  const char* ops[]   = { "task", "all of", "any of", "not" };
  int         op      = static_cast<int>(e.op);

  ImGui::SetNextItemWidth(90.0f * scale_cai());
  if (ImGui::Combo("##op", &op, ops, 4))
  {
    e.op = static_cast<mm::success_expr::op_type>(op);
    if (e.op == mm::success_expr::op_type::task)
    {
      e.children.clear();
      if (e.task_id.empty() && !tasks.empty())
        e.task_id = tasks.front();
    }
    else
    {
      e.task_id.clear();
      if (e.children.empty())
      {
        mm::success_expr child;
        child.task_id = tasks.empty() ? std::string{} : tasks.front();
        e.children.push_back(child);
      }
      if (e.op == mm::success_expr::op_type::not_op && e.children.size() > 1)
        e.children.resize(1);
    }
    changed = true;
  }
  ImGui::SameLine();
  if (e.op == mm::success_expr::op_type::task)
  {
    changed |= ui_id_combo_cai("##task", e.task_id, tasks, false, 160.0f * scale_cai());
    ImGui::SameLine();
  }
  else if (e.op != mm::success_expr::op_type::not_op)
  {
    if (ui_small_button_cai("##addc", ICON_FA_PLUS, "Add a rule to this group"))
    {
      mm::success_expr child;
      child.task_id = tasks.empty() ? std::string{} : tasks.front();
      e.children.push_back(child);
      changed = true;
    }
    ImGui::SameLine();
  }
  if (depth > 0 && ui_small_button_cai("##del", ICON_FA_TRASH, "Delete this rule", theme::k_error))
    remove_me = true;
  if (depth > 0)
    ImGui::SameLine();
  ImGui::NewLine();

  // the children, indented
  if (e.op != mm::success_expr::op_type::task)
  {
    ImGui::Indent(18.0f * scale_cai());
    for (std::size_t i = 0; i < e.children.size(); ++i)
    {
      ImGui::PushID(static_cast<int>(i));
      bool remove_child = false;
      changed |= ui_success_node_cai(e.children[i], tasks, depth + 1, remove_child);
      ImGui::PopID();
      if (remove_child && e.children.size() > 1)
      {
        e.children.erase(e.children.begin() + static_cast<long>(i));
        changed = true;
        break;
      }
    }
    ImGui::Unindent(18.0f * scale_cai());
  }
  return changed;
}

} // namespace


// ---- sizes and labels ------------------------------------------------------------------

float label_width_cai()
{
  return 120.0f * scale_cai();
}

float field_width_cai()
{
  return 200.0f * scale_cai();
}

void ui_label_cai(const char* text, const char* help)
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  if (help != nullptr)
  {
    ImGui::SameLine();
    ui_help_marker_cai(help);
  }
  ImGui::SameLine(label_width_cai());
}

// ---- simple fields ---------------------------------------------------------------------

bool ui_opt_text_cai(const char* id, std::optional<std::string>& value, float width, const char* hint)
{
  std::string v = value.value_or("");
  if (!ui_text_field_cai(id, v, width, hint))
    return false;
  value = v.empty() ? std::nullopt : std::optional<std::string>(v);
  return true;
}

bool ui_required_number_cai(const char* id, double& value, const char* unit_label, float width)
{
  std::optional<double> v = value;
  if (!ui_number_field_cai(id, v, unit_label, width) || !v)
    return false;
  value = *v;
  return true;
}

bool ui_int_cai(const char* id, int& value, int low, int high, float width)
{
  ImGui::SetNextItemWidth(width);
  int v = value;
  ImGui::InputInt(id, &v);
  v = std::clamp(v, low, high);
  if (v == value)
    return false;
  value = v;
  return true;
}

bool ui_text_block_cai(const char* id, mm::text_block& value, const std::string& default_file)
{
  ImGui::PushID(id);
  bool        changed = false;
  const char* forms[] = { "Text", "File in text/" };
  int         form    = value.how == mm::text_block::form::file ? 1 : 0;
  ImGui::SetNextItemWidth(150.0f * scale_cai());
  if (ImGui::Combo("##form", &form, forms, 2))
  {
    if (form == 1)
    {
      value.how = mm::text_block::form::file;
      if (value.file.empty())
        value.file = default_file.empty() ? std::string("text.txt") : default_file;   // never an empty name
    }
    else
    {
      value.how = value.lines.size() > 1 ? mm::text_block::form::lines : mm::text_block::form::single;
      if (value.lines.empty())
        value.lines = { std::string{} };
    }
    changed = true;
  }
  ImGui::SameLine();
  ui_help_marker_cai("Text: type it here (Enter makes a new line).\n"
                     "File in text/: a .txt file in the mission's text/ folder (UTF-8).");

  if (value.how == mm::text_block::form::file)
  {
    std::string name = value.file;
    if (ui_text_field_cai("##file", name, -1.0f))
    {
      if (!name.empty())
      {
        value.file = name;
        changed    = true;
      }
    }
    if (value.file.empty())
      ImGui::TextColored(theme::k_error_text, "Type the file name (for example %s).", default_file.empty() ? "text.txt" : default_file.c_str());
  }
  else
  {
    // stored as one JSON string when it is one line, as a list of lines otherwise
    const std::string shown = join_lines_cai(value.lines);
    std::string       edited;
    if (committed_multiline_cai("##text", shown, ImVec2(-1.0f, ImGui::GetTextLineHeight() * 5.0f), edited) && edited != shown)
    {
      value.lines = split_lines_cai(edited);
      value.how   = value.lines.size() > 1 ? mm::text_block::form::lines : mm::text_block::form::single;
      changed     = true;
    }
  }
  ImGui::PopID();
  return changed;
}

bool ui_opt_text_block_cai(const char* id, const char* label, std::optional<mm::text_block>& value, const std::string& default_file)
{
  ImGui::PushID(id);
  bool use     = value.has_value();
  bool changed = false;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());   // check boxes line up with the fields (FIXES D47)
  if (ImGui::Checkbox(label, &use))
  {
    if (use)
      value = mm::text_block{ mm::text_block::form::single, { std::string{} }, {}, {} };
    else
      value.reset();
    changed = true;
  }
  if (value)
    changed |= ui_text_block_cai("##tb", *value, default_file);
  ImGui::PopID();
  return changed;
}

// ---- positions -------------------------------------------------------------------------

bool ui_lat_lon_cai(const char* id, double& lat, double& lon, std::optional<double>* elev_ft, const form_ctx& ctx)
{
  ImGui::PushID(id);
  bool        changed = false;
  const float w       = 110.0f * scale_cai();

  ui_label_cai("lat, lon");
  changed |= ui_coordinate_field_cai("##lat", lat, w);
  ImGui::SameLine();
  changed |= ui_coordinate_field_cai("##lon", lon, w);
  ImGui::SameLine();
  auto lmbda_capture = [&](bool camera) {
    if (!ctx.sim.is_ready_cai())
      return;   // the world is not loaded yet: nothing to capture
    const auto p = point_from_sim_cai(ctx.sim, camera);
    lat          = round6_cai(p.lat);
    lon          = round6_cai(p.lon);
    if (elev_ft != nullptr && elev_ft->has_value())
      *elev_ft = std::round((camera ? ctx.sim.camera_cai().elev_m : ctx.sim.plane_cai().elev_m) * k_ft_per_m);
    changed = true;
  };
  // build 78: "Paste position": "32.01, 34.88", N/S/E/W, degrees minutes seconds, a map link
  if (ui_small_button_cai("##paste_pos", ICON_FA_PASTE,
                          "Paste position from the clipboard: \"32.0114, 34.8867\", \"N32 00 41 E034 53 12\", "
                          "32\xC2\xB0" "00'41\"N 34\xC2\xB0" "53'12\"E, or a map link with @lat,lon"))
  {
    const std::string pasted   = paste_cai();
    const auto        position = mx::util::parse_position_cai(pasted);
    if (position)
    {
      lat     = round6_cai(position->lat);
      lon     = round6_cai(position->lon);
      changed = true;
      LOG_DEBUG("designer: paste position: {:.6f}, {:.6f}", lat, lon);
    }
    else
    {
      const std::string shown = pasted.size() > 40 ? pasted.substr(0, 40) + "..." : pasted;
      if (ctx.session != nullptr)
        ctx.session->set_status_cai(fmt::format("Paste position: no position in \"{}\"", shown), true);
      LOG_INFO("designer: paste position: no position in \"{}\"", shown);
    }
  }
  ImGui::SameLine();
  if (ui_small_button_cai("##cap_plane", ICON_FA_PLANE, "Capture: where the plane is now"))
    lmbda_capture(false);
  ImGui::SameLine();
  if (ui_small_button_cai("##cap_cam", ICON_FA_EYE, "Capture: where the camera is now"))
    lmbda_capture(true);
  if (ctx.session != nullptr)
  {
    // build 40: pick the position with a click on the map
    const ImGuiID field   = ImGui::GetID("##pick");
    const bool    waiting = ctx.session->map_pick_cai() && ctx.session->map_pick_cai()->field == field;
    ImGui::SameLine();
    if (ui_small_button_cai("##pick", waiting ? ICON_FA_TIMES : ICON_FA_MAP_MARKER_ALT,
                            waiting ? "Cancel picking on the map" : "Pick on map: click the position on the Map window"))
    {
      if (waiting)
        ctx.session->cancel_map_pick_cai();
      else
        ctx.session->request_map_pick_cai(field, "Click the position on the map");
    }
    if (ctx.session->show_point_on_map)
    {
      // build 42: show this position on the map
      ImGui::SameLine();
      if (ui_small_button_cai("##show_map", ICON_FA_MAP_MARKED_ALT, "Show this position on the map"))
        ctx.session->show_point_on_map(lat, lon, fmt::format("{:.6f}, {:.6f}", lat, lon));
    }
    if (const auto picked = ctx.session->take_map_pick_cai(field))
    {
      lat     = round_coord_cai(picked->first);
      lon     = round_coord_cai(picked->second);
      changed = true;
    }
  }

  if (elev_ft != nullptr)
  {
    // on the ground (the plugin finds the ground height), or a height above sea level
    bool on_ground = !elev_ft->has_value();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
    if (ImGui::Checkbox("on the ground", &on_ground))
    {
      if (on_ground)
        elev_ft->reset();
      else
        *elev_ft = std::round(ctx.sim.plane_cai().elev_m * k_ft_per_m);   // start from the plane's height
      changed = true;
    }
    ImGui::SameLine();
    ui_help_marker_cai("On the ground: the plugin finds the ground height there.\n"
                       "Off: a height above sea level (0 = sea level).");
    if (!on_ground)
    {
      ui_label_cai("elevation", "Height above sea level (MSL). 0 = sea level.");
      changed |= ui_length_field_cai("##elev", *elev_ft, length_unit::ft, ctx.units, w);
    }
  }
  ImGui::PopID();
  return changed;
}

bool ui_center_ref_cai(const char* id, mm::center_ref& value, const form_ctx& ctx, bool allow_own_target, bool allow_plane, bool with_elevation)
{
  ImGui::PushID(id);
  bool changed = false;

  // step 1: the mode
  constexpr std::size_t k_target_label_chars = 16;
  enum mode_index { own = 0, at_point, at_leg_target, at_task, at_trigger, at_plane };
  int mode = own;
  if (value.at)
    mode = at_point;
  else if (value.leg_target)
    mode = at_leg_target;
  else if (value.task)
    mode = at_task;
  else if (value.trigger)
    mode = at_trigger;
  else if (value.plane)
    mode = at_plane;

  const char* plane_name = ctx.leg.empty() ? "the plane when the mission starts" : "the plane when this leg starts";
  // "target: land" names this leg's target task, cut at k_target_label_chars (FIXES D63)
  std::string own_name = "target (not set yet)";
  for (const auto& l : ctx.mission.flight_plan.legs)
    if (l.id == ctx.leg && !l.target.task.empty())
    {
      own_name = "target: " + l.target.task;
      if (l.target.task.size() > k_target_label_chars)
        own_name = "target: " + l.target.task.substr(0, k_target_label_chars) + "\xE2\x80\xA6";   // "..."
    }
  const char* names[] = { own_name.c_str(), "a point", "another leg's target", "a task's area center", "a trigger's area center", plane_name };
  ui_label_cai("at", "Where it is:\n"
                     "  target          - this leg's target (its target task).\n"
                     "  a point         - lat / lon you type or capture.\n"
                     "  another leg's target - the target of the leg you choose.\n"
                     "  a task's area center    - the center of that task's area (a circle's center,\n"
                     "                            the middle of a polygon; land / hover: its leg's target).\n"
                     "  a trigger's area center - the same, for a trigger's area.\n"
                     "  the plane - where the plane is when this leg starts (leg items) or when the\n"
                     "              mission starts (whole-mission items); add an offset to move it.\n"
                     "Every choice can have an offset (a distance on a bearing).");
  ImGui::SetNextItemWidth(field_width_cai());
  if (ImGui::BeginCombo("##mode", names[mode]))
  {
    for (int i = 0; i < 6; ++i)
    {
      if ((i == own && !allow_own_target) || (i == at_plane && !allow_plane))
        continue;
      if (ImGui::Selectable(names[i], i == mode) && i != mode)
      {
        auto offset = value.offset;
        auto notes  = value.comments;
        value       = mm::center_ref{};
        value.comments = notes;
        if (i != own)
          value.offset = offset;
        const auto legs = leg_ids_of_cai(ctx.mission);
        switch (i)
        {
          case at_point:      value.at = point_from_sim_cai(ctx.sim, false); value.at->lat = round6_cai(value.at->lat); value.at->lon = round6_cai(value.at->lon); break;
          case at_leg_target: value.leg_target = legs.empty() ? std::string{} : (ctx.leg.empty() ? legs.front() : ctx.leg); break;
          case at_task:
          {
            mm::task_ref r;
            r.leg  = ctx.leg.empty() ? (legs.empty() ? std::string{} : legs.front()) : ctx.leg;
            const auto tasks = task_ids_of_cai(ctx.mission, r.leg);
            r.task = tasks.empty() ? std::string{} : tasks.front();
            value.task = r;
            break;
          }
          case at_trigger:
          {
            const auto trs = trigger_ids_of_cai(ctx.mission);
            value.trigger  = trs.empty() ? std::string{} : trs.front();
            break;
          }
          case at_plane: value.plane = true; break;
          default: break;
        }
        mode    = i;
        changed = true;
      }
    }
    ImGui::EndCombo();
  }

  // step 2: the fields of the mode
  switch (mode)
  {
    case at_point:
      changed |= ui_lat_lon_cai("##pt", value.at->lat, value.at->lon, with_elevation ? &value.at->elev_ft : nullptr, ctx);
      break;
    case at_leg_target:
      ui_label_cai("leg");
      changed |= ui_id_combo_cai("##leg", *value.leg_target, leg_ids_of_cai(ctx.mission), false, field_width_cai());
      break;
    case at_task:
    {
      ui_label_cai("leg");
      if (ui_id_combo_cai("##tleg", value.task->leg, leg_ids_of_cai(ctx.mission), false, field_width_cai()))
      {
        const auto tasks  = task_ids_of_cai(ctx.mission, value.task->leg);
        value.task->task  = tasks.empty() ? std::string{} : tasks.front();
        changed           = true;
      }
      ui_label_cai("task");
      changed |= ui_id_combo_cai("##ttask", value.task->task, task_ids_of_cai(ctx.mission, value.task->leg), false, field_width_cai());
      break;
    }
    case at_trigger:
      ui_label_cai("trigger");
      changed |= ui_id_combo_cai("##trig", *value.trigger, trigger_ids_of_cai(ctx.mission), false, field_width_cai());
      break;
    default:
      break;
  }

  // step 3: the offset (not for the own target)
  if (mode != own)
  {
    bool use = value.offset.has_value();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
    if (ImGui::Checkbox("offset", &use))
    {
      if (use)
      {
        value.offset              = mm::position_offset{};
        value.offset->bearing_deg = 0.0;
        value.offset->distance_m  = 50.0;
      }
      else
        value.offset.reset();
      changed = true;
    }
    ImGui::SameLine();
    ui_help_marker_cai("Move the position: a distance on a bearing.\n"
                       "bearing from: north, or the plane's heading.\n"
                       "plus wing span: adds this many wing spans to the distance.");
    if (value.offset)
    {
      ui_group_box_begin_cai();   // build 36: the offset's fields in one box
      auto& o = *value.offset;
      ui_label_cai("bearing");
      changed |= ui_number_field_cai("##brg", o.bearing_deg, "deg", 80.0f * scale_cai(), "0 (north)");
      ImGui::SameLine();
      const char* froms[] = { "from north", "from the plane's heading" };
      int         from    = o.bearing_from.value_or(mm::bearing_ref::north) == mm::bearing_ref::north ? 0 : 1;
      ImGui::SetNextItemWidth(170.0f * scale_cai());
      if (ImGui::Combo("##from", &from, froms, 2))
      {
        o.bearing_from = from == 0 ? std::nullopt : std::optional<mm::bearing_ref>(mm::bearing_ref::plane_heading);
        changed        = true;
      }
      ui_label_cai("distance");
      changed |= ui_length_field_cai("##dist", o.distance_m, length_unit::m, ctx.units, 100.0f * scale_cai(), "0 m");
      ui_label_cai("plus wing span");
      changed |= ui_number_field_cai("##ws", o.plus_wing_span, "x", 80.0f * scale_cai(), "0 (none)");
      ui_group_box_end_cai();
    }
  }
  ImGui::PopID();
  return changed;
}

// The height of a placed object (FIXES D50): "relative to the ground" (default) with the
// height above ground (empty / 0 = on the ground), or - for a point only - the height
// above sea level (the point's elev_ft).
bool ui_show_distance_cai(const char* id, std::optional<double>& value_m, const std::string& inherited_hint)
{
  ui_label_cai("show within", "The 3D object is shown while the plane is this close (100 m .. 50 nm).\n"
                              "Far objects cost nothing: they are not created until the plane comes near.\n"
                              "Empty: the object's value, else 10 nm. 0.05 nm = about 100 m.");
  ImGui::PushID(id);
  std::optional<double> nm = value_m ? std::optional<double>(std::round(*value_m / 1852.0 * 1000.0) / 1000.0) : std::nullopt;
  const bool changed = ui_number_field_cai("##nm", nm, "nm", 90.0f * scale_cai(), inherited_hint.c_str());
  if (value_m)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "= %.0f m", *value_m);
  }
  ImGui::PopID();
  if (!changed)
    return false;
  value_m = nm ? std::optional<double>(std::round(*nm * 1852.0)) : std::nullopt;
  return true;
}

// A hint like "10 nm (default)".
std::string show_distance_hint_cai(double m, const char* source)
{
  return fmt::format("{:g} nm ({})", std::round(m / 1852.0 * 100.0) / 100.0, source);
}

bool ui_object_height_cai(const char* id, mm::center_ref& at, std::optional<double>& above_ground_ft, const form_ctx& ctx)
{
  ImGui::PushID(id);
  bool        changed  = false;
  const float w        = 100.0f * scale_cai();
  const bool  is_point = at.at.has_value();
  bool        relative = !(is_point && at.at->elev_ft);

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
  if (!is_point)
    ImGui::BeginDisabled();
  if (ImGui::Checkbox("relative to the ground", &relative))
  {
    if (relative)
      at.at->elev_ft.reset();
    else
    {
      at.at->elev_ft = std::round(ctx.sim.plane_cai().elev_m * k_ft_per_m);   // start from the plane's height
      above_ground_ft.reset();
    }
    changed = true;
  }
  if (!is_point)
    ImGui::EndDisabled();
  ImGui::SameLine();
  ui_help_marker_cai(is_point ? "Ticked: the height above the ground under the object (empty or 0 = on the ground).\n"
                                "Unticked: a height above sea level (0 = sea level)."
                              : "The height above the ground under the object (empty or 0 = on the ground).\n"
                                "A height above sea level needs a point position.");
  if (relative)
  {
    ui_label_cai("above ground");
    changed |= ui_length_field_cai("##agl", above_ground_ft, length_unit::ft, ctx.units, w, "0 = on the ground");
  }
  else
  {
    ui_label_cai("above sea level");
    changed |= ui_length_field_cai("##msl", at.at->elev_ft, length_unit::ft, ctx.units, w, "0 = sea level");
  }
  ImGui::PopID();
  return changed;
}

bool ui_opt_center_ref_cai(const char* id, std::optional<mm::center_ref>& value, const form_ctx& ctx, bool allow_plane, bool with_elevation)
{
  mm::center_ref c = value.value_or(mm::center_ref{});
  if (!ui_center_ref_cai(id, c, ctx, true, allow_plane, with_elevation))
    return false;
  value = c.is_own_target() && c.comments.empty() ? std::nullopt : std::optional<mm::center_ref>(c);
  return true;
}

bool ui_range_ft_cai(const char* id, const char* label, std::optional<mm::value_range>& value, const form_ctx& ctx, const char* help)
{
  ImGui::PushID(id);
  bool changed = false;
  bool use     = value.has_value();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
  if (ImGui::Checkbox(label, &use))
  {
    if (use)
      value = mm::value_range{ 0.0, 1000.0, {} };
    else
      value.reset();
    changed = true;
  }
  if (help != nullptr)
  {
    ImGui::SameLine();
    ui_help_marker_cai(help);
  }
  if (value)
  {
    const float w = 90.0f * scale_cai();
    ui_label_cai("from .. to");
    changed |= ui_length_field_cai("##low", value->low, length_unit::ft, ctx.units, w);
    ImGui::SameLine();
    changed |= ui_length_field_cai("##high", value->high, length_unit::ft, ctx.units, w);
  }
  ImGui::PopID();
  return changed;
}

// ---- areas -----------------------------------------------------------------------------

bool ui_area_cai(const char* id, mm::area& value, const form_ctx& ctx, bool allow_own_center, std::optional<bool>* on_ground)
{
  ImGui::PushID(id);
  bool changed = false;

  // step 1: the shape
  int         shape    = std::holds_alternative<mm::area_circle>(value.shape) ? 0 : 1;
  const char* shapes[] = { "circle", "polygon" };
  ui_label_cai("shape");
  ImGui::SetNextItemWidth(field_width_cai());
  if (ImGui::Combo("##shape", &shape, shapes, 2))
  {
    if (shape == 0)
    {
      mm::area_circle c;
      c.radius_m  = 50.0;
      value.shape = c;
    }
    else
    {
      // a small square around the plane
      mm::area_polygon poly;
      const auto       p = ctx.sim.plane_cai();
      const double     d = 0.003;
      for (const auto& [dl, dn] : { std::pair{ d, -d }, std::pair{ d, d }, std::pair{ -d, d }, std::pair{ -d, -d } })
      {
        mm::point pt;
        pt.lat = round6_cai(p.lat + dl);
        pt.lon = round6_cai(p.lon + dn);
        poly.points.push_back(pt);
      }
      value.shape = poly;
    }
    changed = true;
  }

  // step 2: circle: center + radius in m or nm
  if (auto* c = std::get_if<mm::area_circle>(&value.shape))
  {
    if (allow_own_center)
      changed |= ui_opt_center_ref_cai("##center", c->center, ctx, false, false);   // an area is flat: no height (FIXES D56)
    else
    {
      // a task's area needs its own center (FIXES D30): "own target" is not offered
      mm::center_ref center = c->center.value_or(mm::center_ref{});
      if (ui_center_ref_cai("##center", center, ctx, false, false, false))
      {
        c->center = center;
        changed   = true;
      }
    }
    const bool in_nm = c->radius_nm.has_value();
    ui_label_cai("radius");
    if (in_nm)
      changed |= ui_length_field_cai("##rnm", c->radius_nm, length_unit::nm, ctx.units, 100.0f * scale_cai(), "radius");
    else
      changed |= ui_length_field_cai("##rm", c->radius_m, length_unit::m, ctx.units, 100.0f * scale_cai(), "50");
    ImGui::SameLine();
    bool nm = in_nm;
    if (ImGui::Checkbox("in nm", &nm))
    {
      if (nm)
      {
        c->radius_nm = std::round(c->radius_m.value_or(1852.0) / 1852.0 * 100.0) / 100.0;
        c->radius_m.reset();
      }
      else
      {
        c->radius_m = std::round(c->radius_nm.value_or(1.0) * 1852.0);
        c->radius_nm.reset();
      }
      changed = true;
    }
  }

  // step 3: polygon: the points
  if (auto* poly = std::get_if<mm::area_polygon>(&value.shape))
  {
    for (std::size_t i = 0; i < poly->points.size(); ++i)
    {
      ImGui::PushID(static_cast<int>(i));
      auto& pt = poly->points[i];
      changed |= ui_lat_lon_cai("##p", pt.lat, pt.lon, nullptr, ctx);
      ImGui::SameLine();
      if (poly->points.size() > 3 && ui_small_button_cai("##delp", ICON_FA_TRASH, "Delete this point", theme::k_error))
      {
        poly->points.erase(poly->points.begin() + static_cast<long>(i));
        changed = true;
        ImGui::PopID();
        break;
      }
      ImGui::NewLine();
      ImGui::PopID();
    }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());
    if (ui_button_cai(ICON_FA_PLANE " Add point at the plane"))
    {
      auto pt = point_from_sim_cai(ctx.sim, false);
      pt.lat  = round6_cai(pt.lat);
      pt.lon  = round6_cai(pt.lon);
      poly->points.push_back(pt);
      changed = true;
    }
    ImGui::SameLine();
    if (ui_button_cai(ICON_FA_EYE " at the camera"))
    {
      auto pt = point_from_sim_cai(ctx.sim, true);
      pt.lat  = round6_cai(pt.lat);
      pt.lon  = round6_cai(pt.lon);
      poly->points.push_back(pt);
      changed = true;
    }
  }

  // step 4a: on ground (build 34: here, right above the height band it controls)
  if (on_ground != nullptr)
  {
    ui_label_cai("on ground", "Any: the subject may be on the ground or flying.\n"
                              "On the ground / In the air: it must be.\n"
                              "The height band below is for \"In the air\" only.");
    if (ui_optional_bool_cai("##ground", *on_ground, "Any (does not matter)", "On the ground", "In the air", field_width_cai()))
    {
      changed = true;
      if (!(on_ground->has_value() && !**on_ground))   // not "In the air": no height band (one undo brings both back)
      {
        value.agl_ft.reset();
        value.elev_ft.reset();
      }
      else if (!value.agl_ft && !value.elev_ft)   // "In the air": above sea level by default (build 36)
        value.elev_ft = mm::value_range{ 0.0, 1000.0, {} };
    }
  }
  const bool in_the_air = on_ground == nullptr || (on_ground->has_value() && !**on_ground);

  // step 4b: one height band (FIXES D55): none, above ground, or above sea level.
  // Only for "In the air" (build 34), unless one is still set.
  if (in_the_air || value.agl_ft || value.elev_ft)
  {
    // build 36: above sea level first (the default for "In the air"), none last
    int         band    = value.elev_ft ? 0 : (value.agl_ft ? 1 : 2);
    const char* bands[] = { "above sea level", "above ground", "none (any height)" };
    ui_label_cai("height band", "none: any height counts.\n"
                                "above ground: measured from the ground right under the subject\n"
                                "  (\"fly low over the area\", \"hover at 20 ft\").\n"
                                "above sea level: the altitude (\"cross at 3000 to 5000 ft\").\n"
                                "Saved in feet; shown in your units.");
    ImGui::SetNextItemWidth(field_width_cai());
    if (ImGui::Combo("##band", &band, bands, 3))
    {
      auto keep = value.agl_ft ? value.agl_ft : value.elev_ft;   // keep the numbers when switching
      if (!keep)
        keep = mm::value_range{ 0.0, 1000.0, {} };
      value.agl_ft.reset();
      value.elev_ft.reset();
      if (band == 0)
        value.elev_ft = keep;
      else if (band == 1)
        value.agl_ft = keep;
      changed = true;
    }
    auto* r = value.agl_ft ? &value.agl_ft : (value.elev_ft ? &value.elev_ft : nullptr);
    if (r != nullptr)
    {
      const float w = 90.0f * scale_cai();
      ui_label_cai("from .. to");
      changed |= ui_length_field_cai("##low", (*r)->low, length_unit::ft, ctx.units, w);
      ImGui::SameLine();
      changed |= ui_length_field_cai("##high", (*r)->high, length_unit::ft, ctx.units, w);
    }
  }
  ImGui::PopID();
  return changed;
}

// ---- actions ---------------------------------------------------------------------------

namespace
{

// "go to leg" and "end mission" end an action list (CODING_STANDARD: flow actions).
bool is_flow_action_cai(const mm::action& a)
{
  return std::holds_alternative<mm::action_start_leg>(a.kind) || std::holds_alternative<mm::action_end_mission>(a.kind);
}

// The action list that just got a new row, and which row: the form scrolls to it once.
ImGuiID     g_scroll_list = 0;
std::size_t g_scroll_row  = 0;

} // namespace

bool ui_actions_cai(const char* id, mm::action_list& value, const form_ctx& ctx)
{
  ImGui::PushID(id);
  const ImGuiID list_id = ImGui::GetID("##list");
  bool          changed = false;
  // index = the action kind's index in mm::action_kind_var
  const char* kinds[] = { "play message", "go to leg", "reveal leg", "set variable", "end mission" };
  const bool  flow_kind[] = { false, true, false, false, true };

  ImGui::TextColored(theme::k_text_dim, "Run from top to bottom");
  ImGui::SameLine();
  ui_help_marker_cai("The actions run in this order, top to bottom.\n"
                     "  play message - shows a message (and plays its sound); messages queue up.\n"
                     "  reveal leg   - shows a hidden leg in the flight plan (it does not start it).\n"
                     "  set variable - gives a variable a new value.\n"
                     "  go to leg    - ends the leg now and starts the chosen leg.\n"
                     "  end mission  - ends the mission now, with success or fail.\n"
                     "\"go to leg\" and \"end mission\" end the list: only one of them, always last.\n"
                     "Without them, a leg that succeeds starts the next leg in the list.");

  std::size_t flow_count = 0;
  for (const auto& a : value)
    flow_count += is_flow_action_cai(a) ? 1 : 0;

  for (std::size_t i = 0; i < value.size(); ++i)
  {
    ImGui::PushID(static_cast<int>(i));
    auto&      a       = value[i];
    const bool is_flow = is_flow_action_cai(a);
    int        kind    = static_cast<int>(a.kind.index());

    // scroll to a row that was just added
    if (g_scroll_list == list_id && g_scroll_row == i)
    {
      ImGui::SetScrollHereY(0.5f);
      g_scroll_list = 0;
    }

    // step 1: the kind (a flow kind only when this list has none yet, or this row is it)
    ImGui::SetNextItemWidth(120.0f * scale_cai());
    if (ImGui::BeginCombo("##kind", kinds[kind]))
    {
      for (int k = 0; k < 5; ++k)
      {
        const bool allowed = !flow_kind[k] || is_flow || flow_count == 0;
        if (!allowed)
          ImGui::BeginDisabled();
        if (ImGui::Selectable(kinds[k], k == kind) && k != kind)
        {
          const auto legs = leg_ids_of_cai(ctx.mission);
          const auto msgs = message_ids_of_cai(ctx.mission);
          const auto vars = variable_ids_of_cai(ctx.mission);
          switch (k)
          {
            case 0: a.kind = mm::action_play_message{ msgs.empty() ? std::string{} : msgs.front() }; break;
            case 1: a.kind = mm::action_start_leg{ legs.empty() ? std::string{} : legs.front() }; break;
            case 2: a.kind = mm::action_reveal_leg{ legs.empty() ? std::string{} : legs.front() }; break;
            case 3: a.kind = mm::action_set_variable{ vars.empty() ? std::string{} : vars.front(), mm::value::make_bool(true) }; break;
            default: a.kind = mm::action_end_mission{}; break;
          }
          changed = true;
        }
        if (!allowed)
        {
          ImGui::EndDisabled();
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ui_tooltip_cai("This list already has \"go to leg\" or \"end mission\" (only one, always last).");
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();

    // step 2: its fields
    const float w = 150.0f * scale_cai();
    if (auto* p = std::get_if<mm::action_play_message>(&a.kind))
      changed |= ui_id_combo_cai("##msg", p->message, message_ids_of_cai(ctx.mission), false, w);
    else if (auto* sl = std::get_if<mm::action_start_leg>(&a.kind))
      changed |= ui_id_combo_cai("##leg", sl->leg, leg_ids_of_cai(ctx.mission), false, w);
    else if (auto* r = std::get_if<mm::action_reveal_leg>(&a.kind))
      changed |= ui_id_combo_cai("##rleg", r->leg, leg_ids_of_cai(ctx.mission), false, w);
    else if (auto* v = std::get_if<mm::action_set_variable>(&a.kind))
    {
      changed |= ui_id_combo_cai("##var", v->name, variable_ids_of_cai(ctx.mission), false, w * 0.8f);
      ImGui::SameLine();
      changed |= ui_value_cai("##val", v->val);
    }
    else if (auto* e = std::get_if<mm::action_end_mission>(&a.kind))
    {
      const char* results[] = { "success", "fail" };
      int         res       = e->result == mm::action_end_mission::result_type::success ? 0 : 1;
      ImGui::SetNextItemWidth(w);
      if (ImGui::Combo("##res", &res, results, 2))
      {
        e->result = res == 0 ? mm::action_end_mission::result_type::success : mm::action_end_mission::result_type::fail;
        changed   = true;
      }
    }

    // step 3: move up (not the flow action: it stays last) / delete
    ImGui::SameLine();
    bool stop = false;
    if (i > 0 && !is_flow && ui_small_button_cai("##up", ICON_FA_ARROW_UP, "Move up"))
    {
      std::swap(value[i], value[i - 1]);
      changed = stop = true;
    }
    if (i > 0 && !is_flow && !stop)
      ImGui::SameLine();
    if (!stop && ui_small_button_cai("##del", ICON_FA_TRASH, "Delete this action", theme::k_error))
    {
      value.erase(value.begin() + static_cast<long>(i));
      changed = stop = true;
    }
    ImGui::PopID();
    if (stop)
      break;
  }

  // step 4: keep the flow action last (after a kind change)
  const auto flow_it = std::find_if(value.begin(), value.end(), is_flow_action_cai);
  if (flow_it != value.end() && std::next(flow_it) != value.end())
  {
    std::rotate(flow_it, std::next(flow_it), value.end());
    changed = true;
  }

  // step 5: add (before the flow action, which stays last); the form scrolls to the new row
  if (ui_button_cai(ICON_FA_PLUS " Add action"))
  {
    const auto msgs = message_ids_of_cai(ctx.mission);
    mm::action a;
    a.kind               = mm::action_play_message{ msgs.empty() ? std::string{} : msgs.front() };
    const auto  pos      = std::find_if(value.begin(), value.end(), is_flow_action_cai);
    const auto  index    = static_cast<std::size_t>(pos - value.begin());
    value.insert(pos, a);
    g_scroll_list = list_id;
    g_scroll_row  = index;
    changed       = true;
  }
  ImGui::PopID();
  return changed;
}

// ---- success rules ---------------------------------------------------------------------

bool ui_success_cai(const char* id, std::optional<mm::success_expr>& value, const mm::leg& leg)
{
  ImGui::PushID(id);
  bool changed = false;
  bool custom  = value.has_value();
  std::vector<std::string> tasks;
  for (const auto& t : leg.tasks)
    tasks.push_back(t.id);

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width_cai());   // the field column
  if (ImGui::Checkbox("Custom success rule", &custom))
  {
    if (custom)
    {
      mm::success_expr all;
      all.op = mm::success_expr::op_type::all_of;
      for (const auto& t : tasks)
      {
        mm::success_expr child;
        child.task_id = t;
        all.children.push_back(child);
      }
      if (all.children.empty())
        all.children.emplace_back();
      value = all;
    }
    else
      value.reset();
    changed = true;
  }
  ImGui::SameLine();
  ui_help_marker_cai("Off: the leg succeeds when every mandatory task is done.\n"
                     "On: build the rule from groups:\n"
                     "  all of - every rule inside must be true\n"
                     "  any of - at least one rule inside must be true\n"
                     "  not    - the rule inside must be false\n"
                     "  task   - this task is done");
  if (value)
  {
    bool remove_root = false;
    changed |= ui_success_node_cai(*value, tasks, 0, remove_root);
  }
  ImGui::PopID();
  return changed;
}

// ---- values, combos --------------------------------------------------------------------

bool ui_value_cai(const char* id, mm::value& value)
{
  ImGui::PushID(id);
  bool        changed = false;
  const char* types[] = { "yes/no", "whole number", "number", "text" };
  int         type    = static_cast<int>(value.type);
  ImGui::SetNextItemWidth(110.0f * scale_cai());
  if (ImGui::Combo("##type", &type, types, 4))
  {
    switch (type)
    {
      case 0: value = mm::value::make_bool(false); break;
      case 1: value = mm::value::make_int(0); break;
      case 2: value = mm::value::make_number(0.0); break;
      default: value = mm::value::make_text(""); break;
    }
    changed = true;
  }
  ImGui::SameLine();
  const float w = 110.0f * scale_cai();
  switch (value.type)
  {
    case mm::value::kind::boolean:
      changed |= ImGui::Checkbox("##b", &value.b);
      break;
    case mm::value::kind::integer:
    {
      double d = static_cast<double>(value.i);
      if (ui_required_number_cai("##i", d, nullptr, w))
      {
        value.i = static_cast<std::int64_t>(std::llround(d));
        changed = true;
      }
      break;
    }
    case mm::value::kind::number:
      changed |= ui_required_number_cai("##d", value.d, nullptr, w);
      break;
    case mm::value::kind::text:
      changed |= ui_text_field_cai("##s", value.s, w * 1.5f, "text");
      break;
  }
  ImGui::PopID();
  return changed;
}

bool ui_id_combo_cai(const char* id, std::string& value, const std::vector<std::string>& choices, bool allow_empty, float width)
{
  bool        changed = false;
  const bool  known   = value.empty() || std::find(choices.begin(), choices.end(), value) != choices.end();
  std::string shown   = value.empty() ? std::string("(none)") : value;
  if (!known)
    shown += "  (missing)";
  ImGui::SetNextItemWidth(width);
  if (!known)
    ImGui::PushStyleColor(ImGuiCol_Text, theme::k_error_text);
  const bool open = ImGui::BeginCombo(id, shown.c_str());
  if (!known)
    ImGui::PopStyleColor();
  if (open)
  {
    if (allow_empty && ImGui::Selectable("(none)", value.empty()))
    {
      value.clear();
      changed = true;
    }
    for (const auto& c : choices)
      if (ImGui::Selectable(((c == value ? ICON_FA_CHECK "  " : "     ") + c).c_str(), c == value) && c != value)
      {
        value   = c;
        changed = true;
      }
    if (choices.empty())
      ImGui::TextColored(theme::k_text_dim, "nothing to choose yet");
    ImGui::EndCombo();
  }
  return changed;
}

bool ui_subject_cai(const char* id, std::optional<mm::subject_type>& value)
{
  const char* names[] = { "the plane", "the camera" };
  int         cur     = value.value_or(mm::subject_type::plane) == mm::subject_type::plane ? 0 : 1;
  ImGui::SetNextItemWidth(field_width_cai());
  if (!ImGui::Combo(id, &cur, names, 2))
    return false;
  value = cur == 0 ? std::nullopt : std::optional<mm::subject_type>(mm::subject_type::camera);
  return true;
}

// ---- id lists --------------------------------------------------------------------------

std::vector<std::string> leg_ids_of_cai(const mm::mission& m)
{
  std::vector<std::string> out;
  for (const auto& l : m.flight_plan.legs)
    out.push_back(l.id);
  return out;
}

std::vector<std::string> task_ids_of_cai(const mm::mission& m, const std::string& leg_id)
{
  std::vector<std::string> out;
  for (const auto& l : m.flight_plan.legs)
    if (l.id == leg_id)
      for (const auto& t : l.tasks)
        out.push_back(t.id);
  return out;
}

std::vector<std::string> trigger_ids_of_cai(const mm::mission& m)
{
  std::vector<std::string> out;
  for (const auto& t : m.triggers)
    out.push_back(t.id);
  return out;
}

std::vector<std::string> message_ids_of_cai(const mm::mission& m)
{
  std::vector<std::string> out;
  for (const auto& x : m.messages)
    out.push_back(x.id);
  return out;
}

std::vector<std::string> object_ids_of_cai(const mm::mission& m)
{
  std::vector<std::string> out;
  for (const auto& x : m.objects)
    out.push_back(x.id);
  return out;
}

std::vector<std::string> variable_ids_of_cai(const mm::mission& m)
{
  std::vector<std::string> out;
  for (const auto& x : m.variables)
    out.push_back(x.id);
  return out;
}

} // namespace mx::ui
