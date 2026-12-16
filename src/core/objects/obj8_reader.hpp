#pragma once
// =====================================================================================
// core/objects/obj8_reader.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reads an X-Plane OBJ8 text file into plain triangles for the 3D object preview
//   (step 14b-1). No XPLM, no UI: safe on a worker thread, unit tested.
//
// What is read (everything else is skipped):
//   header      "A" or "I", then "800", then "OBJ"
//   TEXTURE     the texture file name (kept for step 14b-2)
//   VT          x y z  nx ny nz  s t          (meters; X east, Y up, Z south)
//   IDX10 / IDX the index table
//   TRIS        offset count                 (into the index table)
//   ATTR_LOD    near far: only the first (closest) LOD's triangles are kept
//   ANIM_*      ignored: animated parts are drawn in their rest pose
// Limits: k_obj8_max_vertices / k_obj8_max_indices keep a broken or huge file from
// eating memory; past them the file is refused with a clear error.
//
// Functions:
//   read_obj8_cai()       - from a file.
//   parse_obj8_cai()      - from text (the tests use it).
// =====================================================================================

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mx::objects
{

inline constexpr std::size_t k_obj8_max_vertices = 1000000;
inline constexpr std::size_t k_obj8_max_indices  = 3000000;

// obj8_mesh
// Role: the triangles of one object: positions (3 floats a vertex) and 3 indices a
//       triangle, the size, and what the preview tells the user.
struct obj8_mesh
{
  std::vector<float>         positions;   // x, y, z per vertex
  std::vector<float>         uvs;         // s, t per vertex (for textures, step 14b-2)
  std::vector<std::uint32_t> triangles;   // 3 indices per triangle
  std::array<float, 3>       min{ 0.0f, 0.0f, 0.0f };
  std::array<float, 3>       max{ 0.0f, 0.0f, 0.0f };
  std::string                texture;     // TEXTURE as written ("" = none)
  int                        lod_count{ 0 };   // ATTR_LOD blocks seen (only the first is kept)
  bool                       has_animation{ false };

  std::size_t triangle_count_cai() const { return triangles.size() / 3; }
};

// obj8_result
// Role: a mesh, or the reason there is none.
struct obj8_result
{
  bool        ok{ false };
  obj8_mesh   mesh;
  std::string error;
};

obj8_result parse_obj8_cai(const std::string& text);
obj8_result read_obj8_cai(const std::filesystem::path& file);

} // namespace mx::objects
