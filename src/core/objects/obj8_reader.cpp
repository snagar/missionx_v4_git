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

#include "core/util/number_parse.hpp"

namespace mx::objects
{

obj8_result parse_obj8_cai(const std::string& text)
{
  // The whole file is in memory; numbers are read in place (core/util/number_parse:
  // locale-free, no std::from_chars). Header like WED: an optional UTF-8 BOM, a line
  // starting with A or I, a line starting with 800 (a copyright may follow), OBJ.
  namespace mu = mx::util;
  obj8_result r;
  auto&       m   = r.mesh;
  const char* p   = text.data();
  const char* end = p + text.size();
  std::vector<std::uint32_t>                       idx;    // the index table
  std::vector<std::pair<std::size_t, std::size_t>> tris;   // TRIS offset, count (first LOD only)
  bool keep = true;                                        // false after the first LOD ended

  // step 1: the header
  if (end - p >= 3 && static_cast<unsigned char>(p[0]) == 0xEF && static_cast<unsigned char>(p[1]) == 0xBB && static_cast<unsigned char>(p[2]) == 0xBF)
    p += 3;
  mu::skip_spaces_cai(p, end);
  const bool line1 = p < end && (*p == 'A' || *p == 'I');
  mu::next_line_cai(p, end);
  std::uint32_t version = 0;
  const bool    line2   = mu::parse_uint_cai(p, end, version) && version == 800;
  mu::next_line_cai(p, end);
  const bool line3 = mu::next_word_cai(p, end) == "OBJ";
  mu::next_line_cai(p, end);
  if (!line1 || !line2 || !line3)
  {
    r.error = "not an OBJ8 file (the header must be A or I, 800, OBJ)";
    return r;
  }

  // step 2: the commands we use
  while (p < end)
  {
    const std::string_view word = mu::next_word_cai(p, end);
    if (word.empty() || word[0] == '#')
    {
      mu::next_line_cai(p, end);
      continue;
    }
    if (word == "VT")
    {
      if (m.positions.size() / 3 >= k_obj8_max_vertices)
      {
        r.error = "too many vertices for the preview";
        return r;
      }
      float v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
      for (float& f : v)
        mu::parse_float_cai(p, end, f);
      m.positions.insert(m.positions.end(), { v[0], v[1], v[2] });
      m.uvs.insert(m.uvs.end(), { v[6], v[7] });
    }
    else if (word == "IDX10" || word == "IDX")
    {
      if (idx.size() >= k_obj8_max_indices)
      {
        r.error = "too many indices for the preview";
        return r;
      }
      std::uint32_t v = 0;
      while (mu::parse_uint_cai(p, end, v))
        idx.push_back(v);
    }
    else if (word == "TEXTURE")
    {
      mu::skip_spaces_cai(p, end);
      const char* start = p;
      while (p < end && *p != '\r' && *p != '\n')
        ++p;
      m.texture.assign(start, static_cast<std::size_t>(p - start));
      while (!m.texture.empty() && (m.texture.back() == ' ' || m.texture.back() == '\t'))
        m.texture.pop_back();
    }
    else if (word == "ATTR_LOD")
    {
      ++m.lod_count;
      keep = m.lod_count <= 1;   // the first LOD (closest) only
    }
    else if (word == "TRIS")
    {
      std::uint32_t offset = 0, count = 0;
      if (mu::parse_uint_cai(p, end, offset) && mu::parse_uint_cai(p, end, count) && keep)
        tris.emplace_back(offset, count);
    }
    else if (word.substr(0, 5) == "ANIM_")
    {
      m.has_animation = true;   // drawn as written (animation: a later step)
    }
    mu::next_line_cai(p, end);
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
  // the whole file at once (WED does the same), then parsed in place
  in.seekg(0, std::ios::end);
  const auto size = static_cast<std::size_t>(std::max<std::streamoff>(0, in.tellg()));
  in.seekg(0, std::ios::beg);
  std::string text(size, '\0');
  if (size > 0 && !in.read(text.data(), static_cast<std::streamsize>(size)))
  {
    obj8_result r;
    r.error = "the file cannot be read";
    return r;
  }
  return parse_obj8_cai(text);
}

} // namespace mx::objects
