#pragma once
// =====================================================================================
// plugin/xp_map_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   The "Mission-X" layer on X-Plane's map (step 15): draws the 2D map cue shapes that
//   map_cue_source_cai keeps (core/map). X-Plane only (XPLMMap, SDK 3.0+).
//
// Flow:
//   create_cai()  -> registers a map creation hook (once); adds the layer now when the user map
//                    already exists. X-Plane deletes the layer with its map (closing the
//                    map window); the hook adds it again when the map opens again.
//   draw (OpenGL) -> lines and rings, projected with XPLMMapProject; points as small
//                    squares sized in map UI units (same size at any zoom).
//   labels        -> XPLMDrawMapLabel at each labelled shape.
//   destroy_cai() -> removes the layer (plugin disable).
//
// The layer shows a checkbox in the map's layer list too (X-Plane's own on/off).
// =====================================================================================

#include "core/map/map_cue_source.hpp"

namespace mx::plugin
{

inline constexpr float k_label_near_px = 24.0f;   // build 91: labels closer than this share a place
inline constexpr float k_label_line_px = 16.0f;   // build 91: a second label there moves down this much

// The layer's name in X-Plane's map.
inline constexpr const char* k_map_layer_name = "Mission-X v4";   // not to be mixed up with v3 (FIXES M2)

// xp_map_layer_cai
// Role: see the file comment.
class xp_map_layer_cai
{
public:
  explicit xp_map_layer_cai(const mx::map::map_cue_source_cai& source) : m_source(source) {}
  ~xp_map_layer_cai() { destroy_cai(); }
  xp_map_layer_cai(const xp_map_layer_cai&)            = delete;
  xp_map_layer_cai& operator=(const xp_map_layer_cai&) = delete;

  void create_cai();
  void destroy_cai();

private:
  void make_layer_cai();

  static void map_created_cai(const char* map_id, void* refcon);
  static void will_be_deleted_cai(void* layer, void* refcon);
  static void draw_cai(void* layer, const float bounds[4], float zoom, float ui_units, int style, void* projection, void* refcon);
  static void labels_cai(void* layer, const float bounds[4], float zoom, float ui_units, int style, void* projection, void* refcon);

  const mx::map::map_cue_source_cai& m_source;
  void*                              m_layer{ nullptr };
  bool                               m_hooked{ false };
};

} // namespace mx::plugin
