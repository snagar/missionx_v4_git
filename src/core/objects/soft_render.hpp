#pragma once
// =====================================================================================
// core/objects/soft_render.hpp
// Developer: Snagar.Dev
//
// Role:
//   Draws an obj8_mesh into an RGBA picture on the CPU (step 14b-1): flat shading, a depth
//   buffer, no textures yet. No OpenGL, so it runs on a worker thread and in unit tests,
//   the same in X-Plane, the test app and VR. The UI only uploads the finished picture.
//
// The view (preview_view): the camera turns around "target" (default: the middle of the
// object): yaw (around the up axis), pitch (looking down), zoom (1 = the whole object
// fits; k_preview_zoom_min .. k_preview_zoom_max).
//
// Functions:
//   render_mesh_cai()  - the picture for a view.
//   pick_mesh_cai()    - the point of the object under a pixel (double-click zoom).
//   mesh_center_cai()  - the middle of the object's box.
// =====================================================================================

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/objects/obj8_reader.hpp"

namespace mx::objects
{

inline constexpr double k_preview_zoom_min     = 0.2;
inline constexpr double k_preview_zoom_max     = 20.0;
inline constexpr double k_preview_fov_deg      = 35.0;
inline constexpr double k_preview_default_yaw  = 35.0;
inline constexpr double k_preview_default_pitch = 25.0;

using vec3 = std::array<float, 3>;

struct preview_view
{
  double              yaw_deg{ k_preview_default_yaw };
  double              pitch_deg{ k_preview_default_pitch };   // -85 .. 85
  double              zoom{ 1.0 };
  std::optional<vec3> target;   // none = the middle of the object
};

// preview_image
// Role: RGBA pixels, row 0 at the top.
struct preview_image
{
  int                       width{ 0 };
  int                       height{ 0 };
  std::vector<std::uint8_t> rgba;
};

preview_image       render_mesh_cai(const obj8_mesh& mesh, const preview_view& view, int width, int height);
std::optional<vec3> pick_mesh_cai(const obj8_mesh& mesh, const preview_view& view, int width, int height, int px, int py);
vec3                mesh_center_cai(const obj8_mesh& mesh);

} // namespace mx::objects
