// =====================================================================================
// src/ui/tools/template_check_panel.cpp
// Developer: Snagar.Dev
//
// Role: see template_check_panel.hpp (build 102 fix20).
// =====================================================================================

#include "ui/tools/template_check_panel.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <random>

#include <fmt/format.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include "core/generate/leg_builder.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::ui
{

namespace
{

constexpr int    k_seed_max          = 999999;
constexpr float  k_list_share        = 0.42f;    // the share of a set's cell for the file list
constexpr float  k_canvas_margin_px  = 6.0f;
constexpr double k_view_min_m        = 30.0;     // the drawing shows at least this far from the spot
constexpr double k_view_grow         = 1.15;
constexpr double k_road_width_m      = 9.0;
constexpr double k_ring_step_m       = 25.0;
constexpr float  k_min_circle_px     = 3.0f;
constexpr float  k_hover_extra_px    = 3.0f;
constexpr float  k_heading_extra_px  = 5.0f;
constexpr double k_deg_to_rad        = 3.14159265358979323846 / 180.0;

const ImVec4 k_error_colour{ 0.90f, 0.30f, 0.25f, 1.0f };
const ImVec4 k_warning_colour{ 0.95f, 0.70f, 0.20f, 1.0f };
const ImVec4 k_note_colour{ 0.60f, 0.75f, 0.90f, 1.0f };
const ImVec4 k_good_colour{ 0.35f, 0.80f, 0.40f, 1.0f };
const ImU32  k_canvas_bg     = IM_COL32(32, 38, 44, 255);
const ImU32  k_road_colour   = IM_COL32(85, 85, 90, 255);
const ImU32  k_ring_colour   = IM_COL32(70, 80, 90, 255);
const ImU32  k_spot_colour   = IM_COL32(255, 255, 255, 220);
const ImU32  k_missing_ring  = IM_COL32(255, 60, 60, 255);
const ImU32  k_hover_ring    = IM_COL32(120, 200, 255, 200);
const ImU32  k_label_colour  = IM_COL32(200, 200, 200, 255);

// a pool's colour: the same pool is always the same colour
ImU32 pool_colour_cai(const std::string& pool, float alpha = 0.85f)
{
  const std::size_t hash = std::hash<std::string>{}(pool);
  const float       hue  = static_cast<float>(hash % 360) / 360.0f;
  const float       sat  = 0.55f + static_cast<float>((hash / 360) % 30) / 100.0f;
  return ImColor::HSV(hue, sat, 0.95f, alpha);
}

const ImVec4& level_colour_cai(generate::issue_level level)
{
  switch (level)
  {
    case generate::issue_level::error: return k_error_colour;
    case generate::issue_level::warning: return k_warning_colour;
    case generate::issue_level::note: break;
  }
  return k_note_colour;
}

const ImVec4& state_colour_cai(generate::object_state state)
{
  switch (state)
  {
    case generate::object_state::found: return k_good_colour;
    case generate::object_state::region_only: return k_note_colour;
    case generate::object_state::private_only: return k_warning_colour;
    case generate::object_state::missing: break;
  }
  return k_error_colour;
}

} // namespace

// ---------------------------------------------------------------- settings

template_check_settings load_tool_settings_cai(const std::filesystem::path& file)
{
  template_check_settings settings;
  std::ifstream           input(file, std::ios::binary);
  if (!input)
    return settings;
  const auto doc = nlohmann::json::parse(input, nullptr, false);
  if (doc.is_object())
  {
    settings.xplane_folder = doc.value("xplane_folder", std::string{});
    settings.template_file = doc.value("template_file", std::string{});
  }
  return settings;
}

bool save_tool_settings_cai(const std::filesystem::path& file, const template_check_settings& settings)
{
  std::ofstream output(file, std::ios::binary);
  if (!output)
    return false;
  output << nlohmann::json{ { "xplane_folder", settings.xplane_folder }, { "template_file", settings.template_file } }.dump(2) << '\n';
  return static_cast<bool>(output);
}

// ---------------------------------------------------------------- the panel

template_check_panel_cai::template_check_panel_cai(std::filesystem::path settings_file)
  : m_settings_file(std::move(settings_file))
{
  m_settings     = load_tool_settings_cai(m_settings_file);
  m_installs     = generate::xplane_installs_cai();
  m_seed_counter = static_cast<unsigned int>(std::random_device{}() % k_seed_max);
  // the remembered folder, else the first X-Plane found
  if (m_settings.xplane_folder.empty() && !m_installs.empty())
    m_settings.xplane_folder = util::to_utf8_cai(m_installs.front());
  if (!m_settings.xplane_folder.empty())
    use_xplane_folder_cai(m_settings.xplane_folder);
  if (!m_settings.template_file.empty())
    load_template_cai(m_settings.template_file);
}

void template_check_panel_cai::save_cai()
{
  if (!m_settings_file.empty())
    (void)save_tool_settings_cai(m_settings_file, m_settings);
}

void template_check_panel_cai::use_xplane_folder_cai(const std::string& folder)
{
  m_folder_text            = folder;
  m_settings.xplane_folder = folder;
  m_library                = {};
  m_library_ready          = generate::is_xplane_folder_cai(util::from_utf8_cai(folder));
  if (m_library_ready)
    m_library = generate::build_library_cai(util::from_utf8_cai(folder));
  if (m_check && m_check->data)
    m_objects = generate::objects_report_cai(*m_check->data, m_library);
  m_sets_made = false;
  save_cai();
}

void template_check_panel_cai::load_template_cai(const std::string& file)
{
  m_file_text              = file;
  m_settings.template_file = file;
  m_check                  = generate::check_template_file_cai(util::from_utf8_cai(file));
  m_objects.clear();
  if (m_check->data)
    m_objects = generate::objects_report_cai(*m_check->data, m_library);
  m_choice    = 0;
  m_sets_made = false;
  save_cai();
}

std::vector<std::pair<generate::set_choice, std::string>> template_check_panel_cai::choices_cai() const
{
  std::vector<std::pair<generate::set_choice, std::string>> choices;
  if (!m_check || !m_check->data)
    return choices;
  for (const auto& made : m_check->data->scenarios)
    choices.push_back({ { generate::set_source::scenario, made.id }, fmt::format("Scenario: {}", made.title) });
  for (const auto& [name, variants] : m_check->data->scenes)
    choices.push_back({ { generate::set_source::scene, name }, fmt::format("Scene: {} ({} variant{})", name, variants.size(), variants.size() == 1 ? "" : "s") });
  if (!m_check->data->hospital_scene.empty())
    choices.push_back({ { generate::set_source::hospital, "" }, "The hospital scene" });
  return choices;
}

void template_check_panel_cai::rebuild_set_cai(int index)
{
  const auto choices = choices_cai();
  if (choices.empty() || !m_check || !m_check->data)
    return;
  const auto& choice = choices[static_cast<std::size_t>(std::clamp(m_choice, 0, static_cast<int>(choices.size()) - 1))].first;
  const auto  seed   = static_cast<unsigned int>(std::clamp(m_seed_text[static_cast<std::size_t>(index)], 0, k_seed_max));
  m_sets[static_cast<std::size_t>(index)] = generate::make_scene_set_cai(*m_check->data, choice, seed, m_library, m_as_in_xplane);
}

void template_check_panel_cai::make_sets_cai()
{
  for (int index = 0; index < k_template_check_sets; ++index)
  {
    m_seed_counter = (m_seed_counter * 7919u + 104729u) % static_cast<unsigned int>(k_seed_max);
    m_seed_text[static_cast<std::size_t>(index)] = static_cast<int>(m_seed_counter);
    rebuild_set_cai(index);
  }
  m_sets_made = true;
}

std::optional<ImVec2> template_check_panel_cai::object_screen_cai(int set, std::size_t object) const
{
  if (set < 0 || set >= k_template_check_sets || object >= m_drawn_at[static_cast<std::size_t>(set)].size())
    return std::nullopt;
  return m_drawn_at[static_cast<std::size_t>(set)][object];
}

void template_check_panel_cai::ui_draw_cai()
{
  ui_folders_cai();
  ImGui::Separator();
  ui_menu_cai();
  ImGui::Separator();
  if (ImGui::BeginChild("##page", ImVec2(0, 0), ImGuiChildFlags_None))
  {
    switch (m_page)
    {
      case template_check_page::json: ui_json_cai(); break;
      case template_check_page::objects: ui_objects_cai(); break;
      case template_check_page::sets: ui_sets_cai(); break;
    }
  }
  ImGui::EndChild();
}

void template_check_panel_cai::ui_folders_cai()
{
  const float label_w = ImGui::CalcTextSize("Template file").x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
  const float button_w = ImGui::CalcTextSize("Reload").x + ImGui::GetStyle().FramePadding.x * 4.0f;

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("X-Plane folder");
  ImGui::SameLine(label_w);
  const bool has_installs = !m_installs.empty();
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - button_w - (has_installs ? button_w * 1.6f : 0.0f) - ImGui::GetStyle().ItemSpacing.x * 2.0f);
  const bool folder_enter = ImGui::InputText("##xp", &m_folder_text, ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  if (ImGui::Button("Use##xp", ImVec2(button_w, 0)) || folder_enter)
    use_xplane_folder_cai(m_folder_text);
  if (has_installs)
  {
    ImGui::SameLine();
    if (ImGui::Button("Found...", ImVec2(button_w * 1.6f, 0)))
      ImGui::OpenPopup("##installs");
    if (ImGui::BeginPopup("##installs"))
    {
      for (const auto& folder : m_installs)
        if (ImGui::Selectable(util::to_utf8_cai(folder).c_str()))
          use_xplane_folder_cai(util::to_utf8_cai(folder));
      ImGui::EndPopup();
    }
  }
  ImGui::SetCursorPosX(label_w);
  if (!m_library_ready)
    ImGui::TextColored(k_error_colour, "%s", m_folder_text.empty() ? "Type the X-Plane 12 folder (it holds Resources and Custom Scenery)."
                                                                    : "Not an X-Plane folder: no Resources or Custom Scenery in it.");
  else
  {
    ImGui::TextDisabled("Library: %zu packs read, %zu object paths%s%s", m_library.packs_read.size(), m_library.paths.size(),
                        m_library.packs_not_listed.empty() ? "" : fmt::format(", {} packs not in scenery_packs.ini yet", m_library.packs_not_listed.size()).c_str(),
                        m_library.problems.empty() ? "" : fmt::format(", {} problems (hover)", m_library.problems.size()).c_str());
    if (!m_library.problems.empty() && ImGui::IsItemHovered())
    {
      std::string text;
      for (const auto& problem : m_library.problems)
        text += problem + "\n";
      ImGui::SetTooltip("%s", text.c_str());
    }
  }

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Template file");
  ImGui::SameLine(label_w);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - button_w * 2.0f - ImGui::GetStyle().ItemSpacing.x * 2.0f);
  const bool file_enter = ImGui::InputTextWithHint("##file", "the path and the file name, e.g. .../my_pack/template.json", &m_file_text,
                                                   ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  if (ImGui::Button("Load", ImVec2(button_w, 0)) || file_enter)
    load_template_cai(m_file_text);
  ImGui::SameLine();
  ImGui::BeginDisabled(m_settings.template_file.empty());
  if (ImGui::Button("Reload", ImVec2(button_w, 0)))
    load_template_cai(m_settings.template_file);   // after editing the file
  ImGui::EndDisabled();
  ImGui::SetCursorPosX(label_w);
  if (!m_check)
    ImGui::TextDisabled("No template loaded.");
  else
  {
    const int errors   = m_check->count_cai(generate::issue_level::error);
    const int warnings = m_check->count_cai(generate::issue_level::warning);
    ImGui::TextColored(errors > 0 ? k_error_colour : (warnings > 0 ? k_warning_colour : k_good_colour), "%d errors, %d warnings%s", errors, warnings,
                       m_check->data ? "" : " - the plugin cannot read it");
  }
}

void template_check_panel_cai::ui_menu_cai()
{
  struct item
  {
    template_check_page page;
    const char*         label;
  };
  static constexpr item k_items[] = { { template_check_page::json, "1  JSON check" },
                                      { template_check_page::objects, "2  3D objects" },
                                      { template_check_page::sets, "3  Scene sets" } };
  for (const auto& entry : k_items)
  {
    const bool on = m_page == entry.page;
    if (on)
      ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button(entry.label))
      m_page = entry.page;
    if (on)
      ImGui::PopStyleColor();
    ImGui::SameLine();
  }
  ImGui::NewLine();
}

void template_check_panel_cai::ui_json_cai()
{
  if (!m_check)
  {
    ImGui::TextDisabled("Load a template first.");
    return;
  }
  ImGui::Checkbox("Errors", &m_show_errors);
  ImGui::SameLine();
  ImGui::Checkbox("Warnings", &m_show_warnings);
  ImGui::SameLine();
  ImGui::Checkbox("Notes", &m_show_notes);
  if (m_check->issues.empty())
    ImGui::TextColored(k_good_colour, "No problems found.");
  if (ImGui::BeginTable("##issues", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY))
  {
    ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("warning  ").x);
    ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const auto& issue : m_check->issues)
    {
      if ((issue.level == generate::issue_level::error && !m_show_errors) || (issue.level == generate::issue_level::warning && !m_show_warnings)
          || (issue.level == generate::issue_level::note && !m_show_notes))
        continue;
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(level_colour_cai(issue.level), "%s", generate::issue_level_text_cai(issue.level));
      ImGui::TableNextColumn();
      ImGui::TextWrapped("%s", issue.text.c_str());
    }
    ImGui::EndTable();
  }
}

void template_check_panel_cai::ui_objects_cai()
{
  if (!m_check || !m_check->data)
  {
    ImGui::TextDisabled("Load a template the plugin can read first (see the JSON check).");
    return;
  }
  if (!m_library_ready)
  {
    ImGui::TextColored(k_error_colour, "Set the X-Plane folder first: the objects are looked up in its library.");
    return;
  }
  int files = 0, found = 0, empty_pools = 0;
  for (const auto& pool : m_objects)
  {
    files += static_cast<int>(pool.files.size());
    found += pool.found;
    empty_pools += pool.found == 0 ? 1 : 0;
  }
  ImGui::TextColored(empty_pools > 0 ? k_error_colour : (found < files ? k_warning_colour : k_good_colour),
                     "%d of %d files found in %zu pools. %d pools have no file at all (Generate places nothing from them).", found, files, m_objects.size(),
                     empty_pools);
  ImGui::Checkbox("Only the pools with a missing file", &m_only_problems);
  for (const auto& pool : m_objects)
  {
    const bool all = pool.found == static_cast<int>(pool.files.size());
    if (m_only_problems && all)
      continue;
    const ImVec4& colour = pool.found == 0 ? k_error_colour : (all ? k_good_colour : k_warning_colour);
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    const bool open = ImGui::TreeNodeEx(pool.pool.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s   %d / %zu%s", pool.pool.c_str(), pool.found,
                                        pool.files.size(), pool.used ? "" : "   (not used by any scene)");
    ImGui::PopStyleColor();
    if (!open)
      continue;
    if (ImGui::BeginTable(fmt::format("##pool_{}", pool.pool).c_str(), 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
    {
      ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 3.0f);
      ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 1.4f);
      ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthStretch, 1.6f);
      ImGui::TableHeadersRow();
      for (const auto& line : pool.files)
      {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(line.file.c_str());
        ImGui::TableNextColumn();
        ImGui::TextColored(state_colour_cai(line.status.state), "%s", generate::object_state_text_cai(line.status.state));
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", line.status.where.c_str());
      }
      ImGui::EndTable();
    }
    ImGui::TreePop();
  }
}

void template_check_panel_cai::ui_sets_cai()
{
  const auto choices = choices_cai();
  if (choices.empty())
  {
    ImGui::TextDisabled("Load a template the plugin can read first (see the JSON check).");
    return;
  }
  m_choice = std::clamp(m_choice, 0, static_cast<int>(choices.size()) - 1);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
  if (ImGui::BeginCombo("##choice", choices[static_cast<std::size_t>(m_choice)].second.c_str()))
  {
    for (int index = 0; index < static_cast<int>(choices.size()); ++index)
      if (ImGui::Selectable(choices[static_cast<std::size_t>(index)].second.c_str(), index == m_choice))
      {
        m_choice = index;
        make_sets_cai();
      }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  if (ImGui::Button("Make 4 new sets"))
    make_sets_cai();
  ImGui::SameLine();
  if (ImGui::Checkbox("As in X-Plane", &m_as_in_xplane) && m_sets_made)
    for (int index = 0; index < k_template_check_sets; ++index)
      rebuild_set_cai(index);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("On: like Generate in X-Plane: a file X-Plane lacks is replaced from its pool or left out,\n"
                      "and the objects too far from the spot are pulled back.\nOff: every object is drawn; a missing file has a red ring.");
  if (!m_library_ready)
  {
    ImGui::SameLine();
    ImGui::TextColored(k_warning_colour, "(no X-Plane folder: every object is taken as missing)");
  }
  if (!m_sets_made)
    make_sets_cai();

  const ImVec2 room   = ImGui::GetContentRegionAvail();
  const float  gap    = ImGui::GetStyle().ItemSpacing.x;
  const float  cell_w = std::floor((room.x - gap) * 0.5f);
  const float  cell_h = std::floor((room.y - gap) * 0.5f);
  for (int index = 0; index < k_template_check_sets; ++index)
  {
    if (index % 2 == 1)
      ImGui::SameLine();
    ui_one_set_cai(index, cell_w, cell_h);
  }
}

void template_check_panel_cai::ui_one_set_cai(int index, float width, float height)
{
  const auto& set = m_sets[static_cast<std::size_t>(index)];
  ImGui::PushID(index);
  if (ImGui::BeginChild("##set", ImVec2(width, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
  {
    // the line: which set, its seed (type one to see that set again), the scene
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Set %d   seed", index + 1);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    if (ImGui::InputInt("##seed", &m_seed_text[static_cast<std::size_t>(index)], 0, 0, ImGuiInputTextFlags_EnterReturnsTrue))
      rebuild_set_cai(index);
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("The same seed always makes the same set. Type one and press Enter.");
    ImGui::SameLine();
    ImGui::TextDisabled("%s%s", set.scene_name.c_str(),
                        set.road_bearing_deg ? fmt::format("   road {:.0f}\xC2\xB0", *set.road_bearing_deg).c_str() : "");
    if (!set.note.empty())
    {
      ImGui::SameLine();
      ImGui::TextColored(k_warning_colour, "(!)");
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", set.note.c_str());
    }

    const ImVec2 room     = ImGui::GetContentRegionAvail();
    const float  canvas   = std::max(40.0f, std::min(room.y, room.x * (1.0f - k_list_share)) - k_canvas_margin_px);
    const ImVec2 origin   = ImGui::GetCursorScreenPos();
    const ImVec2 centre(origin.x + canvas * 0.5f, origin.y + canvas * 0.5f);
    ImDrawList*  draw     = ImGui::GetWindowDrawList();

    // the view: every object inside, never smaller than k_view_min_m around the spot
    double reach = k_view_min_m;
    for (const auto& object : set.objects)
    {
      const auto at = generate::local_xy_m_cai(generate::k_set_spot_lat, generate::k_set_spot_lon, object.lat, object.lon);
      reach         = std::max(reach, std::hypot(at.east_m, at.north_m) * k_view_grow);
    }
    if (set.hover_spot)
    {
      const auto at = generate::local_xy_m_cai(generate::k_set_spot_lat, generate::k_set_spot_lon, set.hover_spot->lat, set.hover_spot->lon);
      reach         = std::max(reach, (std::hypot(at.east_m, at.north_m) + generate::k_hover_radius_m) * k_view_grow);
    }
    const float px_per_m = static_cast<float>(canvas * 0.5 / reach);
    auto lmbda_screen    = [&](double east_m, double north_m) {
      return ImVec2(centre.x + static_cast<float>(east_m) * px_per_m, centre.y - static_cast<float>(north_m) * px_per_m);
    };

    draw->AddRectFilled(origin, ImVec2(origin.x + canvas, origin.y + canvas), k_canvas_bg);
    draw->PushClipRect(origin, ImVec2(origin.x + canvas, origin.y + canvas), true);
    for (double ring = k_ring_step_m; ring < reach * 1.5; ring += k_ring_step_m)
      draw->AddCircle(centre, static_cast<float>(ring) * px_per_m, k_ring_colour, 0, 1.0f);
    if (set.road_bearing_deg)
    {
      // the road through the spot, as wide as a road
      const double b    = *set.road_bearing_deg * k_deg_to_rad;
      const double far  = reach * 2.0;
      const double half = k_road_width_m * 0.5;
      const ImVec2 corners[4] = { lmbda_screen(std::sin(b) * far + std::cos(b) * half, std::cos(b) * far - std::sin(b) * half),
                                  lmbda_screen(std::sin(b) * far - std::cos(b) * half, std::cos(b) * far + std::sin(b) * half),
                                  lmbda_screen(-std::sin(b) * far - std::cos(b) * half, -std::cos(b) * far + std::sin(b) * half),
                                  lmbda_screen(-std::sin(b) * far + std::cos(b) * half, -std::cos(b) * far - std::sin(b) * half) };
      draw->AddConvexPolyFilled(corners, 4, k_road_colour);
    }
    if (set.hover_spot)
    {
      const auto at = generate::local_xy_m_cai(generate::k_set_spot_lat, generate::k_set_spot_lon, set.hover_spot->lat, set.hover_spot->lon);
      draw->AddCircle(lmbda_screen(at.east_m, at.north_m), static_cast<float>(generate::k_hover_radius_m) * px_per_m, k_hover_ring, 0, 2.0f);
      draw->AddText(lmbda_screen(at.east_m, at.north_m), k_hover_ring, "hover");
    }
    draw->AddLine(ImVec2(centre.x - 5, centre.y), ImVec2(centre.x + 5, centre.y), k_spot_colour);
    draw->AddLine(ImVec2(centre.x, centre.y - 5), ImVec2(centre.x, centre.y + 5), k_spot_colour);

    // the objects: a circle each (its pool's colour, its kind's size), a line for its heading
    const ImVec2 mouse   = ImGui::GetIO().MousePos;
    auto&        drawn   = m_drawn_at[static_cast<std::size_t>(index)];
    drawn.clear();
    int          hovered = -1;
    float        best    = 0.0f;
    for (std::size_t i = 0; i < set.objects.size(); ++i)
    {
      const auto& object = set.objects[i];
      const auto   at    = generate::local_xy_m_cai(generate::k_set_spot_lat, generate::k_set_spot_lon, object.lat, object.lon);
      const ImVec2 where = lmbda_screen(at.east_m, at.north_m);
      drawn.push_back(where);
      const float  r     = std::max(k_min_circle_px, static_cast<float>(generate::pool_kind_radius_m_cai(generate::pool_kind_cai(set.objects[i].pool))) * px_per_m);
      const double h     = object.heading_deg * k_deg_to_rad;
      draw->AddCircleFilled(where, r, pool_colour_cai(set.objects[i].pool));
      draw->AddLine(where, ImVec2(where.x + static_cast<float>(std::sin(h)) * (r + k_heading_extra_px), where.y - static_cast<float>(std::cos(h)) * (r + k_heading_extra_px)),
                    IM_COL32(255, 255, 255, 200), 1.5f);
      const auto state = generate::object_status_cai(m_library, object.file).state;
      if (state != generate::object_state::found && state != generate::object_state::region_only)
        draw->AddCircle(where, r + 1.5f, k_missing_ring, 0, 2.0f);
      const float d = std::hypot(mouse.x - where.x, mouse.y - where.y);
      if (d <= r + k_hover_extra_px && (hovered < 0 || d < best))
      {
        hovered = static_cast<int>(i);
        best    = d;
      }
    }
    // north and the scale
    draw->AddText(ImVec2(origin.x + 4, origin.y + 2), k_label_colour, "N ^");
    const std::string scale = fmt::format("rings {:.0f} m", k_ring_step_m);
    draw->AddText(ImVec2(origin.x + 4, origin.y + canvas - ImGui::GetTextLineHeight() - 2), k_label_colour, scale.c_str());
    draw->PopClipRect();
    ImGui::InvisibleButton("##canvas", ImVec2(canvas, canvas));
    const bool over_canvas = ImGui::IsItemHovered();
    if (over_canvas && hovered >= 0)
    {
      const auto& object = set.objects[static_cast<std::size_t>(hovered)];
      const auto  status = generate::object_status_cai(m_library, object.file);
      const auto  at     = generate::local_xy_m_cai(generate::k_set_spot_lat, generate::k_set_spot_lon, object.lat, object.lon);
      draw->AddCircle(lmbda_screen(at.east_m, at.north_m), 9.0f, k_hover_ring, 0, 2.0f);
      ImGui::BeginTooltip();
      ImGui::Text("%s  (pool %s)", object.name.c_str(), object.pool.c_str());
      ImGui::TextUnformatted(object.file.c_str());
      ImGui::TextColored(state_colour_cai(status.state), "%s%s%s", generate::object_state_text_cai(status.state), status.where.empty() ? "" : ": ",
                         status.where.c_str());
      ImGui::TextDisabled("%.0f m from the spot, heading %.0f\xC2\xB0%s", std::hypot(at.east_m, at.north_m), object.heading_deg,
                          object.roll_deg ? fmt::format(", roll {:.0f}\xC2\xB0", *object.roll_deg).c_str() : "");
      ImGui::EndTooltip();
    }

    // the list beside: every object's file, in its colour
    ImGui::SameLine();
    if (ImGui::BeginChild("##list", ImVec2(0, canvas), ImGuiChildFlags_None))
    {
      if (set.objects.empty())
        ImGui::TextDisabled("No objects.");
      for (std::size_t i = 0; i < set.objects.size(); ++i)
      {
        const auto&  object = set.objects[i];
        const ImVec2 box    = ImGui::GetCursorScreenPos();
        const float  size   = ImGui::GetTextLineHeight() * 0.7f;
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(box.x + size * 0.5f, box.y + ImGui::GetTextLineHeight() * 0.5f), size * 0.5f,
                                                    pool_colour_cai(set.objects[i].pool));
        ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        const bool lit = static_cast<int>(i) == hovered && over_canvas;
        if (lit)
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.47f, 0.78f, 1.0f, 1.0f));
        // the file's name (the whole path is in the tooltip)
        const auto slash = object.file.find_last_of("/\\");
        ImGui::Text("%s: %s", object.name.c_str(), slash == std::string::npos ? object.file.c_str() : object.file.c_str() + slash + 1);
        if (lit)
          ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s\npool %s\n%s", object.file.c_str(), set.objects[i].pool.c_str(),
                            generate::object_state_text_cai(generate::object_status_cai(m_library, object.file).state));
      }
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
  ImGui::PopID();
}

} // namespace mx::ui
