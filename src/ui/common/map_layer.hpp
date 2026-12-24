#pragma once
// =====================================================================================
// ui/common/map_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 55: everything drawn on the world map is a layer in one ordered list (the land
//   lines stay the map's own background). Each layer: on / off, opacity, its own options,
//   a place in the draw order (drawn bottom to top; clicks and hovers go top first). The
//   map's "Layers" menu shows them; the choices are saved in the settings:
//     on / off  - a settings field per layer (map_show_airports, map_show_procedures, ...)
//     opacity   - settings.map_layer_opacity[id] (1 = solid)
//     order     - settings.map_layer_order (ids, bottom first; new layers go where they
//                 were added)
//   Opacity works for any layer: the vertices a layer added this frame get their alpha
//   scaled, so a layer needs no code for it.
//
// Classes:
//   map_layer_cai      - a layer (draw, click, options).
//   map_layer_fn_cai   - a layer made of functions (for small layers and adapters).
//   map_layer_list_cai - the ordered list, its settings, drawing, clicks and the menu.
// =====================================================================================

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>

namespace mx::ui
{

inline constexpr int   k_layer_opacity_step_pct = 20;     // build 74: "Solid" list: 100, 80, ... 0 %
inline constexpr float k_layer_menu_width_em    = 30.0f;  // build 74: the Details table's width
inline constexpr float k_layer_menu_max_screen  = 0.6f;   // build 74: its height, at most this part of the screen

class world_map_view_cai;

inline constexpr float k_layer_min_opacity = 0.0f;   // build 74: 0 % allowed (the part is drawn invisibly; switch it off to save the work)

class map_layer_cai
{
public:
  virtual ~map_layer_cai() = default;
  [[nodiscard]] virtual const char* id_cai() const    = 0;   // "airports" (settings key)
  [[nodiscard]] virtual const char* title_cai() const = 0;   // "Airports"
  [[nodiscard]] virtual const char* icon_cai() const { return ""; }
  [[nodiscard]] virtual const char* help_cai() const { return ""; }
  // hovered: the mouse is over the map
  virtual void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered) = 0;
  // a click on the map; true = this layer took it (the layers under it and the map do not get it)
  virtual bool click_cai(world_map_view_cai& /*view*/, ImVec2 /*screen*/) { return false; }
  // its own options in the Layers menu (nothing = no options)
  virtual void ui_options_cai() {}
  [[nodiscard]] virtual bool has_options_cai() const { return false; }
  // build 74: a short control on the layer's own row (a "Show from" list); nothing = none
  virtual void ui_row_option_cai() {}
  [[nodiscard]] virtual bool has_row_option_cai() const { return false; }
};

class map_layer_fn_cai : public map_layer_cai
{
public:
  map_layer_fn_cai(std::string id, std::string title, std::string icon, std::string help)
    : m_id(std::move(id)), m_title(std::move(title)), m_icon(std::move(icon)), m_help(std::move(help))
  {
  }
  std::function<void(world_map_view_cai&, ImDrawList*, bool)> draw;
  std::function<bool(world_map_view_cai&, ImVec2)>            click;
  std::function<void()>                                       options;

  [[nodiscard]] const char* id_cai() const override { return m_id.c_str(); }
  [[nodiscard]] const char* title_cai() const override { return m_title.c_str(); }
  [[nodiscard]] const char* icon_cai() const override { return m_icon.c_str(); }
  [[nodiscard]] const char* help_cai() const override { return m_help.c_str(); }
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered) override
  {
    if (draw)
      draw(view, dl, hovered);
  }
  bool click_cai(world_map_view_cai& view, ImVec2 screen) override { return click ? click(view, screen) : false; }
  void ui_options_cai() override
  {
    if (options)
      options();
  }
  [[nodiscard]] bool has_options_cai() const override { return static_cast<bool>(options); }
  std::function<void()> row_option;   // build 74
  void ui_row_option_cai() override
  {
    if (row_option)
      row_option();
  }
  [[nodiscard]] bool has_row_option_cai() const override { return static_cast<bool>(row_option); }

private:
  std::string m_id, m_title, m_icon, m_help;
};

class map_layer_list_cai
{
public:
  // The settings it keeps its state in (opacity, order); the host owns them.
  void bind_cai(std::map<std::string, float>* opacity, std::vector<std::string>* order)
  {
    m_opacity = opacity;
    m_order   = order;
  }
  // "on": the layer's on / off setting (nullptr = always on). Added bottom to top.
  void add_cai(map_layer_cai* layer, bool* on);

  // The layers in draw order (bottom first), after the saved order.
  [[nodiscard]] std::vector<map_layer_cai*> ordered_cai() const;
  [[nodiscard]] bool                        is_on_cai(const map_layer_cai* layer) const;
  [[nodiscard]] float                       opacity_cai(const map_layer_cai* layer) const;

  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered) const;
  bool click_cai(world_map_view_cai& view, ImVec2 screen) const;   // top layer first

  // The Layers menu (inside a popup): top layer first; on / off, opacity, options, up / down.
  void ui_menu_cai();

  // Opacity for any drawing: the vertices from "first_vtx" on get their alpha scaled.
  static void scale_alpha_cai(ImDrawList* dl, int first_vtx, float opacity);

private:
  struct entry
  {
    map_layer_cai* layer{ nullptr };
    bool*          on{ nullptr };
  };
  [[nodiscard]] const entry* find_cai(const map_layer_cai* layer) const;
  void                       move_cai(const map_layer_cai* layer, int step);   // +1 = up (drawn later)

  std::vector<entry>             m_entries;   // as added (the default order)
  std::map<std::string, float>*  m_opacity{ nullptr };
  std::vector<std::string>*      m_order{ nullptr };
};

} // namespace mx::ui
