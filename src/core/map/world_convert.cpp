// =====================================================================================
// core/map/world_convert.cpp
// Developer: Snagar.Dev
//
// Role:
//   GeoPackage reading and line simplification (see world_convert.hpp).
// =====================================================================================

#include "core/map/world_convert.hpp"

#include <cmath>
#include <cstring>

#include <fmt/format.h>

#include "core/db/sqlite_db.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::map
{

namespace
{

constexpr const char* k_level_names[k_world_levels] = { "110m", "50m", "10m" };

class wkb_reader
{
public:
  wkb_reader(const unsigned char* p, const unsigned char* end) : m_p(p), m_end(end) {}

  bool geometry_cai(std::vector<std::vector<float>>& out)
  {
    std::uint8_t order = 0;
    if (!u8_cai(order) || order > 1)
      return false;
    m_little = order == 1;
    std::uint32_t type = 0;
    if (!u32_cai(type))
      return false;
    // ISO WKB: +1000 Z, +2000 M, +3000 ZM. EWKB flags in the high bits.
    bool has_z = false, has_m = false;
    if (type & 0x80000000u)
      has_z = true;
    if (type & 0x40000000u)
      has_m = true;
    type &= 0x0FFFFFFFu;
    if (type >= 3000)
    {
      has_z = has_m = true;
      type -= 3000;
    }
    else if (type >= 2000)
    {
      has_m = true;
      type -= 2000;
    }
    else if (type >= 1000)
    {
      has_z = true;
      type -= 1000;
    }
    m_dims = 2 + (has_z ? 1 : 0) + (has_m ? 1 : 0);
    switch (type)
    {
      case 2: return line_cai(out);   // LineString
      case 3:                         // Polygon: rings as lines
      {
        std::uint32_t rings = 0;
        if (!u32_cai(rings))
          return false;
        for (std::uint32_t i = 0; i < rings; ++i)
        {
          if (!line_cai(out))
            return false;
        }
        return true;
      }
      case 5:   // MultiLineString
      case 6:   // MultiPolygon
      case 7:   // GeometryCollection
      {
        std::uint32_t parts = 0;
        if (!u32_cai(parts))
          return false;
        for (std::uint32_t i = 0; i < parts; ++i)
        {
          wkb_reader sub(m_p, m_end);
          if (!sub.geometry_cai(out))
            return false;
          m_p = sub.m_p;
        }
        return true;
      }
      default: return false;   // points and others: not used by the map
    }
  }

private:
  bool line_cai(std::vector<std::vector<float>>& out)
  {
    std::uint32_t n = 0;
    if (!u32_cai(n) || static_cast<std::size_t>(n) * static_cast<std::size_t>(m_dims) * 8u > static_cast<std::size_t>(m_end - m_p))
      return false;
    std::vector<float> line;
    line.reserve(static_cast<std::size_t>(n) * 2u);
    for (std::uint32_t i = 0; i < n; ++i)
    {
      double x = 0, y = 0, extra = 0;
      if (!f64_cai(x) || !f64_cai(y))
        return false;
      for (int d = 2; d < m_dims; ++d)
        f64_cai(extra);
      line.push_back(static_cast<float>(x));   // lon
      line.push_back(static_cast<float>(y));   // lat
    }
    if (line.size() >= 4)
      out.push_back(std::move(line));
    return true;
  }
  bool u8_cai(std::uint8_t& v)
  {
    if (m_p >= m_end)
      return false;
    v = *m_p++;
    return true;
  }
  bool u32_cai(std::uint32_t& v)
  {
    if (m_end - m_p < 4)
      return false;
    v = 0;
    for (int i = 0; i < 4; ++i)
    {
      const auto b = static_cast<std::uint32_t>(m_p[m_little ? i : 3 - i]);
      v |= b << (8 * i);
    }
    m_p += 4;
    return true;
  }
  bool f64_cai(double& d)
  {
    if (m_end - m_p < 8)
      return false;
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
      v |= static_cast<std::uint64_t>(m_p[m_little ? i : 7 - i]) << (8 * i);
    std::memcpy(&d, &v, 8);
    m_p += 8;
    return true;
  }

  const unsigned char* m_p;
  const unsigned char* m_end;
  bool                 m_little{ true };
  int                  m_dims{ 2 };
};

void simplify_range_cai(const std::vector<float>& p, std::size_t a, std::size_t b, double tol2, std::vector<char>& keep)
{
  // iterative Douglas-Peucker (no deep recursion on 100 000-point coastlines)
  std::vector<std::pair<std::size_t, std::size_t>> stack{ { a, b } };
  while (!stack.empty())
  {
    const auto [i0, i1] = stack.back();
    stack.pop_back();
    if (i1 <= i0 + 1)
      continue;
    const double ax = p[2 * i0], ay = p[2 * i0 + 1];
    const double bx = p[2 * i1], by = p[2 * i1 + 1];
    const double dx = bx - ax, dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    double       best = -1.0;
    std::size_t  best_i = i0;
    for (std::size_t i = i0 + 1; i < i1; ++i)
    {
      const double px = p[2 * i] - ax, py = p[2 * i + 1] - ay;
      double       d2 = 0.0;
      if (len2 <= 0.0)
        d2 = px * px + py * py;
      else
      {
        const double cross = px * dy - py * dx;
        d2                 = cross * cross / len2;
      }
      if (d2 > best)
      {
        best   = d2;
        best_i = i;
      }
    }
    if (best > tol2)
    {
      keep[best_i] = 1;
      stack.emplace_back(i0, best_i);
      stack.emplace_back(best_i, i1);
    }
  }
}

} // namespace

bool gpkg_blob_to_lines_cai(const unsigned char* data, std::size_t size, std::vector<std::vector<float>>& out_lines)
{
  if (!data || size < 8 || data[0] != 'G' || data[1] != 'P')
    return false;
  const std::uint8_t flags         = data[3];
  const int          envelope_kind = (flags >> 1) & 0x07;
  static constexpr std::size_t k_envelope_bytes[] = { 0, 32, 48, 48, 64 };
  if (envelope_kind > 4)
    return false;
  const std::size_t header = 8 + k_envelope_bytes[envelope_kind];
  if (flags & 0x10)   // empty geometry
    return true;
  if (size <= header)
    return false;
  wkb_reader r(data + header, data + size);
  return r.geometry_cai(out_lines);
}

std::vector<float> simplify_line_cai(const std::vector<float>& lon_lat, double tolerance_deg)
{
  const std::size_t n = lon_lat.size() / 2;
  if (n <= 2 || tolerance_deg <= 0.0)
    return lon_lat;
  std::vector<char> keep(n, 0);
  keep[0]     = 1;
  keep[n - 1] = 1;
  simplify_range_cai(lon_lat, 0, n - 1, tolerance_deg * tolerance_deg, keep);
  std::vector<float> out;
  for (std::size_t i = 0; i < n; ++i)
  {
    if (keep[i])
    {
      out.push_back(lon_lat[2 * i]);
      out.push_back(lon_lat[2 * i + 1]);
    }
  }
  return out;
}

bool convert_gpkg_cai(const std::filesystem::path& gpkg, world_data& out, convert_report& report, std::string& error)
{
  out = world_data{};
  mx::db::database db;
  if (!db.open_cai(gpkg, mx::db::open_mode::read_only))
  {
    error = fmt::format("cannot open {}: {}", mx::util::to_utf8_cai(gpkg), db.last_error_cai());
    return false;
  }
  if (!db.table_exists_cai("gpkg_contents"))
  {
    error = "not a GeoPackage (no gpkg_contents table)";
    return false;
  }
  {
    mx::db::statement st = db.prepare_cai("select table_name from gpkg_contents order by table_name");
    while (st.step_cai() == mx::db::step_result::row)
      report.tables_seen.push_back(st.column_text_cai(0));
  }
  const auto seen = [&](const std::string& name) {
    for (const auto& t : report.tables_seen)
    {
      if (t == name)
        return true;
    }
    return false;
  };

  struct wanted
  {
    const char*      pattern;
    world_layer_kind kind;
  };
  static constexpr wanted k_wanted[] = {
    { "ne_{}_coastline", world_layer_kind::coastline },
    { "ne_{}_admin_0_boundary_lines_land", world_layer_kind::border },
    { "ne_{}_lakes", world_layer_kind::lake },
  };

  for (int li = 0; li < k_world_levels; ++li)
  {
    for (const auto& w : k_wanted)
    {
      const std::string table = fmt::format(fmt::runtime(w.pattern), k_level_names[li]);
      if (!seen(table))
      {
        report.tables_missing.push_back(table);
        continue;
      }
      std::string column = "geom";
      {
        mx::db::statement st = db.prepare_cai("select column_name from gpkg_geometry_columns where table_name = ?1");
        st.bind_text_cai(1, table);
        if (st.valid_cai() && st.step_cai() == mx::db::step_result::row)
          column = st.column_text_cai(0);
      }
      world_layer layer;
      layer.kind              = w.kind;
      std::size_t       bad   = 0;
      mx::db::statement rows  = db.prepare_cai(fmt::format("select \"{}\" from \"{}\"", column, table));
      if (!rows.valid_cai())
      {
        report.tables_missing.push_back(table + " (" + db.last_error_cai() + ")");
        continue;
      }
      std::vector<std::vector<float>> lines;
      while (rows.step_cai() == mx::db::step_result::row)
      {
        lines.clear();
        const std::string blob = rows.column_blob_cai(0);
        if (!gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), lines))
        {
          ++bad;
          continue;
        }
        for (const auto& line : lines)
          layer.add_line_cai(simplify_line_cai(line, k_simplify_deg[static_cast<std::size_t>(li)]));
      }
      report.bad_geometries += bad;
      report.tables_used.push_back(fmt::format("{} -> level {} ({}): {} lines, {} points{}", table, li, k_level_names[li], layer.lines.size(),
                                               layer.points.size() / 2, bad ? fmt::format(", {} bad geometries skipped", bad) : std::string()));
      out.levels[static_cast<std::size_t>(li)].present = true;
      out.levels[static_cast<std::size_t>(li)].layers.push_back(std::move(layer));
    }
  }
  if (!out.has_any_cai())
  {
    error = "none of the Natural Earth tables were found";
    return false;
  }
  return true;
}

} // namespace mx::map
