// =====================================================================================
// core/objects/soft_render.cpp
// Developer: Snagar.Dev
//
// Role:
//   The CPU renderer of the 3D object preview (see soft_render.hpp).
// =====================================================================================

#include "core/objects/soft_render.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mx::objects
{
namespace
{

constexpr double k_pi = 3.14159265358979323846;

// The colours (RGB): the background from top to bottom, and the object's base colour.
constexpr std::array<int, 3> k_bg_top    = { 58, 64, 75 };
constexpr std::array<int, 3> k_bg_bottom = { 30, 34, 40 };
constexpr std::array<int, 3> k_base      = { 190, 198, 210 };

vec3 sub_cai(const vec3& a, const vec3& b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
vec3 add_cai(const vec3& a, const vec3& b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
vec3 mul_cai(const vec3& a, float k) { return { a[0] * k, a[1] * k, a[2] * k }; }
float dot_cai(const vec3& a, const vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
vec3 cross_cai(const vec3& a, const vec3& b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
vec3 norm_cai(const vec3& a)
{
  const float l = std::sqrt(dot_cai(a, a));
  return l > 1e-12f ? mul_cai(a, 1.0f / l) : vec3{ 0.0f, 0.0f, 0.0f };
}

vec3 vertex_cai(const obj8_mesh& m, std::uint32_t i)
{
  return { m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2] };
}

// camera
// Role: where the eye is and how it looks, for one view and picture size.
struct camera
{
  vec3  eye{};
  vec3  right{};
  vec3  up{};
  vec3  forward{};
  float focal{ 1.0f };   // pixels
  float near_m{ 0.01f };
};

camera camera_cai(const obj8_mesh& m, const preview_view& view, int width, int height)
{
  camera     c;
  const vec3 target = view.target ? *view.target : mesh_center_cai(m);
  const vec3 half   = mul_cai(sub_cai(m.max, m.min), 0.5f);
  const double radius   = std::max(0.1, static_cast<double>(std::sqrt(dot_cai(half, half))));
  const double fov      = k_preview_fov_deg * k_pi / 180.0;
  const double zoom     = std::clamp(view.zoom, k_preview_zoom_min, k_preview_zoom_max);
  const double distance = radius / std::sin(fov / 2.0) / zoom;
  const double yaw      = view.yaw_deg * k_pi / 180.0;
  const double pitch    = std::clamp(view.pitch_deg, -85.0, 85.0) * k_pi / 180.0;

  // X east, Y up, Z south: yaw 0 looks from the south
  const vec3 dir = { static_cast<float>(std::cos(pitch) * std::sin(yaw)), static_cast<float>(std::sin(pitch)),
                     static_cast<float>(std::cos(pitch) * std::cos(yaw)) };
  c.eye     = add_cai(target, mul_cai(dir, static_cast<float>(distance)));
  c.forward = mul_cai(dir, -1.0f);
  c.right   = norm_cai(cross_cai(c.forward, { 0.0f, 1.0f, 0.0f }));
  c.up      = cross_cai(c.right, c.forward);
  c.focal   = static_cast<float>(std::min(width, height) / 2.0 / std::tan(fov / 2.0));
  c.near_m  = static_cast<float>(std::max(0.01, distance * 0.01));
  return c;
}

} // namespace

vec3 mesh_center_cai(const obj8_mesh& m)
{
  return mul_cai(add_cai(m.min, m.max), 0.5f);
}

preview_image render_mesh_cai(const obj8_mesh& m, const preview_view& view, int width, int height)
{
  preview_image img;
  img.width  = std::max(1, width);
  img.height = std::max(1, height);
  img.rgba.assign(static_cast<std::size_t>(img.width) * img.height * 4, 255);

  // step 1: the background, a soft vertical gradient
  for (int y = 0; y < img.height; ++y)
  {
    const float k = static_cast<float>(y) / static_cast<float>(img.height);
    for (int x = 0; x < img.width; ++x)
    {
      auto* p = &img.rgba[(static_cast<std::size_t>(y) * img.width + x) * 4];
      for (int ch = 0; ch < 3; ++ch)
        p[ch] = static_cast<std::uint8_t>(k_bg_top[ch] + (k_bg_bottom[ch] - k_bg_top[ch]) * k);
    }
  }
  if (m.triangles.empty())
    return img;

  // step 2: each triangle, flat shaded, with a depth buffer (1/z: bigger = nearer)
  const camera c     = camera_cai(m, view, img.width, img.height);
  const vec3   light = norm_cai(add_cai(add_cai(mul_cai(c.forward, -0.7f), mul_cai(c.up, 0.6f)), mul_cai(c.right, -0.35f)));
  std::vector<float> depth(static_cast<std::size_t>(img.width) * img.height, 0.0f);
  const float  cx = img.width / 2.0f;
  const float  cy = img.height / 2.0f;

  for (std::size_t t = 0; t + 2 < m.triangles.size(); t += 3)
  {
    const vec3 w[3] = { vertex_cai(m, m.triangles[t]), vertex_cai(m, m.triangles[t + 1]), vertex_cai(m, m.triangles[t + 2]) };
    float      sx[3], sy[3], iz[3];
    bool       behind = false;
    for (int k = 0; k < 3; ++k)
    {
      const vec3  v = sub_cai(w[k], c.eye);
      const float z = dot_cai(v, c.forward);
      if (z < c.near_m)
      {
        behind = true;   // a triangle through the camera: left out (zoomed far in)
        break;
      }
      sx[k] = cx + dot_cai(v, c.right) / z * c.focal;
      sy[k] = cy - dot_cai(v, c.up) / z * c.focal;
      iz[k] = 1.0f / z;
    }
    if (behind)
      continue;

    const float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (std::fabs(area) < 1e-6f)
      continue;
    const vec3  n     = norm_cai(cross_cai(sub_cai(w[1], w[0]), sub_cai(w[2], w[0])));
    const float shade = 0.28f + 0.72f * std::fabs(dot_cai(n, light));   // both sides lit
    std::uint8_t col[3];
    for (int ch = 0; ch < 3; ++ch)
      col[ch] = static_cast<std::uint8_t>(std::clamp(k_base[ch] * shade, 0.0f, 255.0f));

    const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ sx[0], sx[1], sx[2] }))));
    const int x1 = std::min(img.width - 1, static_cast<int>(std::ceil(std::max({ sx[0], sx[1], sx[2] }))));
    const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ sy[0], sy[1], sy[2] }))));
    const int y1 = std::min(img.height - 1, static_cast<int>(std::ceil(std::max({ sy[0], sy[1], sy[2] }))));
    for (int y = y0; y <= y1; ++y)
      for (int x = x0; x <= x1; ++x)
      {
        const float px = x + 0.5f;
        const float py = y + 0.5f;
        float       b0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) / area;
        float       b1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) / area;
        float       b2 = 1.0f - b0 - b1;
        if (b0 < 0.0f || b1 < 0.0f || b2 < 0.0f)
          continue;
        const float  z_inv = b0 * iz[0] + b1 * iz[1] + b2 * iz[2];
        const auto   at    = static_cast<std::size_t>(y) * img.width + x;
        if (z_inv <= depth[at])
          continue;
        depth[at] = z_inv;
        auto* p   = &img.rgba[at * 4];
        p[0]      = col[0];
        p[1]      = col[1];
        p[2]      = col[2];
      }
  }
  return img;
}

std::optional<vec3> pick_mesh_cai(const obj8_mesh& m, const preview_view& view, int width, int height, int px, int py)
{
  if (m.triangles.empty() || width <= 0 || height <= 0)
    return std::nullopt;
  const camera c   = camera_cai(m, view, width, height);
  const vec3   ray = norm_cai(add_cai(add_cai(c.forward, mul_cai(c.right, (px + 0.5f - width / 2.0f) / c.focal)),
                                      mul_cai(c.up, -(py + 0.5f - height / 2.0f) / c.focal)));
  float best = std::numeric_limits<float>::max();
  for (std::size_t t = 0; t + 2 < m.triangles.size(); t += 3)
  {
    // Moller-Trumbore
    const vec3  a  = vertex_cai(m, m.triangles[t]);
    const vec3  e1 = sub_cai(vertex_cai(m, m.triangles[t + 1]), a);
    const vec3  e2 = sub_cai(vertex_cai(m, m.triangles[t + 2]), a);
    const vec3  p  = cross_cai(ray, e2);
    const float d  = dot_cai(e1, p);
    if (std::fabs(d) < 1e-9f)
      continue;
    const vec3  s = sub_cai(c.eye, a);
    const float u = dot_cai(s, p) / d;
    if (u < 0.0f || u > 1.0f)
      continue;
    const vec3  q = cross_cai(s, e1);
    const float v = dot_cai(ray, q) / d;
    if (v < 0.0f || u + v > 1.0f)
      continue;
    const float dist = dot_cai(e2, q) / d;
    if (dist > c.near_m && dist < best)
      best = dist;
  }
  if (best == std::numeric_limits<float>::max())
    return std::nullopt;
  return add_cai(c.eye, mul_cai(ray, best));
}

} // namespace mx::objects
