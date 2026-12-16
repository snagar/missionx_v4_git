// =====================================================================================
// core/objects/obj8_reader.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reads OBJ8 text into triangles (see obj8_reader.hpp).
// =====================================================================================

#include "core/objects/obj8_reader.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>

namespace mx::objects
{

obj8_result parse_obj8_cai(const std::string& text)
{
  obj8_result r;
  auto&       m = r.mesh;
  std::istringstream in(text);
  std::string        line;
  std::vector<std::uint32_t> idx;           // the index table
  std::vector<std::pair<std::size_t, std::size_t>> tris;   // TRIS offset, count (first LOD only)
  int  header = 0;                          // lines of the header read
  bool keep   = true;                       // false after the first LOD ended

  while (std::getline(in, line))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    std::istringstream ss(line);
    std::string        word;
    if (!(ss >> word) || word[0] == '#')
      continue;

    // step 1: the header: A/I, 800, OBJ
    if (header < 3)
    {
      const bool good = (header == 0 && (word == "A" || word == "I")) || (header == 1 && word == "800") || (header == 2 && word == "OBJ");
      if (!good)
      {
        r.error = "not an OBJ8 file (the header must be A or I, 800, OBJ)";
        return r;
      }
      ++header;
      continue;
    }

    // step 2: the commands we use
    if (word == "TEXTURE")
    {
      std::getline(ss >> std::ws, m.texture);
    }
    else if (word == "VT")
    {
      if (m.positions.size() / 3 >= k_obj8_max_vertices)
      {
        r.error = "too many vertices for the preview";
        return r;
      }
      float x = 0, y = 0, z = 0, nx = 0, ny = 0, nz = 0, s = 0, t = 0;
      ss >> x >> y >> z >> nx >> ny >> nz >> s >> t;
      m.positions.insert(m.positions.end(), { x, y, z });
      m.uvs.insert(m.uvs.end(), { s, t });
    }
    else if (word == "IDX10" || word == "IDX")
    {
      if (idx.size() >= k_obj8_max_indices)
      {
        r.error = "too many indices for the preview";
        return r;
      }
      std::uint32_t v = 0;
      while (ss >> v)
        idx.push_back(v);
    }
    else if (word == "ATTR_LOD")
    {
      ++m.lod_count;
      keep = m.lod_count <= 1;   // the first LOD (closest) only
    }
    else if (word == "TRIS")
    {
      std::size_t offset = 0, count = 0;
      ss >> offset >> count;
      if (keep)
        tris.emplace_back(offset, count);
    }
    else if (word.rfind("ANIM_", 0) == 0)
    {
      m.has_animation = true;   // drawn in the rest pose
    }
  }
  if (header < 3)
  {
    r.error = "not an OBJ8 file (the header is missing)";
    return r;
  }

  // step 3: the triangles; bad indices are dropped, not trusted
  const auto vertex_count = static_cast<std::uint32_t>(m.positions.size() / 3);
  for (const auto& [offset, count] : tris)
  {
    const std::size_t stop = std::min(idx.size(), offset + count);   // a TRIS past the table is cut
    for (std::size_t i = offset; i + 2 < stop; i += 3)
    {
      const auto a = idx[i], b = idx[i + 1], c = idx[i + 2];
      if (a < vertex_count && b < vertex_count && c < vertex_count)
        m.triangles.insert(m.triangles.end(), { a, b, c });
    }
  }
  if (m.triangles.empty())
  {
    r.error = "the object has no triangles to show";
    return r;
  }

  // step 4: the size (only the vertices the triangles use)
  m.min = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
  m.max = { std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest() };
  for (const auto v : m.triangles)
    for (int k = 0; k < 3; ++k)
    {
      m.min[k] = std::min(m.min[k], m.positions[v * 3 + k]);
      m.max[k] = std::max(m.max[k], m.positions[v * 3 + k]);
    }
  r.ok = true;
  return r;
}

obj8_result read_obj8_cai(const std::filesystem::path& file)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
  {
    obj8_result r;
    r.error = "the file cannot be opened";
    return r;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return parse_obj8_cai(ss.str());
}

} // namespace mx::objects
