#pragma once
// =====================================================================================
// src/ui/tools/template_check_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 102 fix20: the window of the template check tool (tools/template_check): the X-Plane
//   folder and the template file at the top, then three choices: the JSON check, the 3D objects
//   and the scene sets (4 random sets drawn as circles). Plain ImGui (no OpenGL), so the UI tests
//   can run it; the checks are in core/generate/template_check.
//
// Classes:
//   template_check_panel_cai - the whole window's content.
//
// Functions:
//   load_tool_settings_cai() / save_tool_settings_cai() - the remembered folder and file.
// =====================================================================================

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/generate/template_check.hpp"

namespace mx::ui
{

inline constexpr const char* k_template_check_settings_file = "missionx_template_check.json";
inline constexpr int         k_template_check_sets          = 4;

struct template_check_settings
{
  std::string xplane_folder;
  std::string template_file;
};
template_check_settings load_tool_settings_cai(const std::filesystem::path& file);
bool                    save_tool_settings_cai(const std::filesystem::path& file, const template_check_settings& settings);

enum class template_check_page
{
  json,
  objects,
  sets,
};

class template_check_panel_cai
{
public:
  explicit template_check_panel_cai(std::filesystem::path settings_file);

  void ui_draw_cai();

  // for the tests and the command line
  void use_xplane_folder_cai(const std::string& folder);
  void load_template_cai(const std::string& file);
  void make_sets_cai();
  void set_page_cai(template_check_page page) { m_page = page; }

  [[nodiscard]] const generate::library_index&            library_cai() const { return m_library; }
  [[nodiscard]] const std::optional<generate::template_check>& check_cai() const { return m_check; }
  [[nodiscard]] const std::array<generate::scene_set, k_template_check_sets>& sets_cai() const { return m_sets; }
  [[nodiscard]] const std::vector<std::filesystem::path>& installs_cai() const { return m_installs; }
  // where an object of a set was drawn in the last frame (tests: to hover it)
  [[nodiscard]] std::optional<ImVec2> object_screen_cai(int set, std::size_t object) const;

private:
  void ui_folders_cai();
  void ui_menu_cai();
  void ui_json_cai();
  void ui_objects_cai();
  void ui_sets_cai();
  void ui_one_set_cai(int index, float width, float height);
  void rebuild_set_cai(int index);
  void save_cai();
  [[nodiscard]] std::vector<std::pair<generate::set_choice, std::string>> choices_cai() const;

  std::filesystem::path                           m_settings_file;
  template_check_settings                         m_settings;
  std::vector<std::filesystem::path>              m_installs;
  std::string                                     m_folder_text;
  std::string                                     m_file_text;
  generate::library_index                         m_library;
  bool                                            m_library_ready{ false };
  std::optional<generate::template_check>         m_check;
  std::vector<generate::pool_report>              m_objects;
  template_check_page                             m_page{ template_check_page::json };
  bool                                            m_show_errors{ true };
  bool                                            m_show_warnings{ true };
  bool                                            m_show_notes{ true };
  bool                                            m_only_problems{ false };
  int                                             m_choice{ 0 };
  bool                                            m_as_in_xplane{ true };
  std::array<generate::scene_set, k_template_check_sets> m_sets{};
  std::array<int, k_template_check_sets>          m_seed_text{};
  std::array<std::vector<ImVec2>, k_template_check_sets> m_drawn_at{};
  bool                                            m_sets_made{ false };
  unsigned int                                    m_seed_counter{ 0 };
};

} // namespace mx::ui
