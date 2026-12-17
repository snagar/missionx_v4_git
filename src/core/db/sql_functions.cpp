// =====================================================================================
// core/db/sql_functions.cpp
// Developer: Snagar.Dev
//
// Role:
//   v3's Mission-X SQL functions, ported (see sql_functions.hpp).
// =====================================================================================

#include "core/db/sql_functions.hpp"

#include <algorithm>
#include <cmath>
#include <vector>
#include <random>

#include <fmt/format.h>
#include <sqlite3.h>

#include "core/db/sqlite_db.hpp"
#include "core/util/number_parse.hpp"

namespace mx::db
{

namespace
{

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_d2r = k_pi / 180.0;

bool any_null_cai(int argc, sqlite3_value** argv, int first_n)
{
  for (int i = 0; i < first_n && i < argc; ++i)
  {
    if (sqlite3_value_type(argv[i]) == SQLITE_NULL)
      return true;
  }
  return false;
}

double arg_cai(sqlite3_value** argv, int i)
{
  return sqlite3_value_double(argv[i]);
}

void result_text_cai(sqlite3_context* ctx, const std::string& text)
{
  sqlite3_result_text(ctx, text.c_str(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
}

std::string point_text_cai(geo_point p)
{
  return fmt::format("{:.8f},{:.8f}", p.lat, p.lon);   // fmt: "." always
}

// ---- the SQL functions

void fn_calc_distance_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 4))
    return sqlite3_result_null(ctx);
  const double radius = argc > 4 && sqlite3_value_type(argv[4]) != SQLITE_NULL ? arg_cai(argv, 4) : k_geo_earth_radius_nm;
  sqlite3_result_double(ctx, sql_distance_cai(arg_cai(argv, 0), arg_cai(argv, 1), arg_cai(argv, 2), arg_cai(argv, 3), radius));
}

void fn_bearing_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 4))
    return sqlite3_result_null(ctx);
  sqlite3_result_double(ctx, sql_bearing_cai(arg_cai(argv, 0), arg_cai(argv, 1), arg_cai(argv, 2), arg_cai(argv, 3)));
}

void fn_center_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 4))
    return sqlite3_result_null(ctx);
  result_text_cai(ctx, point_text_cai(geo_midpoint_cai({ arg_cai(argv, 0), arg_cai(argv, 1) }, { arg_cai(argv, 2), arg_cai(argv, 3) })));
}

void fn_point_bearing_length_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 4))
    return sqlite3_result_null(ctx);
  result_text_cai(ctx, point_text_cai(geo_destination_cai({ arg_cai(argv, 0), arg_cai(argv, 1) }, arg_cai(argv, 2), arg_cai(argv, 3))));
}

void fn_in_rw_area_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 7))
    return sqlite3_result_null(ctx);
  const double radius = argc > 7 && sqlite3_value_type(argv[7]) != SQLITE_NULL ? arg_cai(argv, 7) : k_geo_earth_radius_m;
  sqlite3_result_int(ctx, geo_in_runway_area_cai({ arg_cai(argv, 0), arg_cai(argv, 1) }, { arg_cai(argv, 2), arg_cai(argv, 3) },
                                                 { arg_cai(argv, 4), arg_cai(argv, 5) }, arg_cai(argv, 6), radius)
                            ? 1
                            : 0);
}

void fn_distance_to_rw_vector_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 6))
    return sqlite3_result_null(ctx);
  const geo_point a{ arg_cai(argv, 2), arg_cai(argv, 3) };
  const geo_point b{ arg_cai(argv, 4), arg_cai(argv, 5) };
  double          along = 0.0, across = 0.0;
  geo_runway_frame_cai(a, b, { arg_cai(argv, 0), arg_cai(argv, 1) }, along, across);
  const double length = sql_distance_cai(a.lat, a.lon, b.lat, b.lon, k_geo_earth_radius_m);
  sqlite3_result_double(ctx, (along < 0.0 || along > length) ? -1.0 : std::abs(across));
}

void fn_in_airport_boundary_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (any_null_cai(argc, argv, 2))
    return sqlite3_result_null(ctx);
  const auto* text = reinterpret_cast<const char*>(sqlite3_value_text(argv[2]));
  if (!text)
    return sqlite3_result_int(ctx, 0);
  const auto poly = geo_parse_points_cai(text);
  sqlite3_result_int(ctx, geo_point_in_polygon_cai({ arg_cai(argv, 0), arg_cai(argv, 1) }, poly) ? 1 : 0);
}

struct way_args
{
  std::vector<geo_point> points;
  double                 lat{ 0.0 }, lon{ 0.0 }, min_nm{ 0.0 }, max_nm{ 0.0 };
};

bool read_way_args_cai(sqlite3_value** argv, way_args& out)
{
  if (sqlite3_value_type(argv[0]) != SQLITE_BLOB)
    return false;
  const auto* data  = static_cast<const unsigned char*>(sqlite3_value_blob(argv[0]));   // before value_bytes
  const auto  size  = static_cast<std::size_t>(sqlite3_value_bytes(argv[0]));
  const int   nodes = sqlite3_value_int(argv[1]);
  if (!data || nodes <= 0)
    return false;
  auto pts = geo_decode_way_cai(data, size, nodes);
  if (!pts)
    return false;
  out.points = std::move(*pts);
  out.lat    = arg_cai(argv, 2);
  out.lon    = arg_cai(argv, 3);
  out.min_nm = arg_cai(argv, 4);
  out.max_nm = arg_cai(argv, 5);
  return true;
}

bool in_range_cai(const way_args& w, geo_point p)
{
  if (w.min_nm < 0.0)
    return true;
  const double d = sql_distance_cai(w.lat, w.lon, p.lat, p.lon, k_geo_earth_radius_nm);
  return d >= w.min_nm && d <= w.max_nm;
}

void fn_way_node_in_range_cai(sqlite3_context* ctx, int /*argc*/, sqlite3_value** argv)
{
  way_args w;
  if (!read_way_args_cai(argv, w))
    return sqlite3_result_int(ctx, 0);
  for (const auto& p : w.points)
  {
    if (in_range_cai(w, p))
      return sqlite3_result_int(ctx, 1);
  }
  sqlite3_result_int(ctx, 0);
}

void fn_way_pick_node_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  way_args w;
  if (!read_way_args_cai(argv, w))
    return sqlite3_result_null(ctx);
  std::vector<std::size_t> valid;
  for (std::size_t i = 0; i < w.points.size(); ++i)
  {
    if (in_range_cai(w, w.points[i]))
      valid.push_back(i);
  }
  if (valid.empty())
    return sqlite3_result_null(ctx);

  std::size_t k = 0;
  if (argc > 6 && sqlite3_value_type(argv[6]) != SQLITE_NULL)
  {
    std::mt19937_64 rng(static_cast<std::uint64_t>(sqlite3_value_int64(argv[6])));   // repeatable (mission seed)
    k = std::uniform_int_distribution<std::size_t>(0, valid.size() - 1)(rng);
  }
  else
  {
    unsigned int rnd = 0;
    sqlite3_randomness(static_cast<int>(sizeof(rnd)), &rnd);   // as v3
    k = rnd % valid.size();
  }
  const std::size_t i      = valid[k];
  const geo_point   picked = w.points[i];
  double            brg    = 0.0;
  if (i + 1 < w.points.size())   // the way's direction at the node: to the next node, else from the previous
    brg = sql_bearing_cai(picked.lat, picked.lon, w.points[i + 1].lat, w.points[i + 1].lon);
  else if (i > 0)
    brg = sql_bearing_cai(picked.lat, picked.lon, w.points[i - 1].lat, w.points[i - 1].lon);
  result_text_cai(ctx, fmt::format("{:.8f},{:.8f},{:.2f}", picked.lat, picked.lon, brg));
}

void fn_parse_geom_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (sqlite3_value_type(argv[0]) != SQLITE_BLOB)
    return sqlite3_result_null(ctx);
  const auto* data  = static_cast<const unsigned char*>(sqlite3_value_blob(argv[0]));
  const auto  size  = static_cast<std::size_t>(sqlite3_value_bytes(argv[0]));
  const int   nodes = argc == 2 ? sqlite3_value_int(argv[1]) : -1;
  if (!data || nodes == 0 || nodes < -1)
    return sqlite3_result_null(ctx);
  const auto pts = geo_decode_way_cai(data, size, nodes);
  if (!pts)
    return sqlite3_result_null(ctx);
  std::string out;
  out.reserve(pts->size() * 24);
  for (std::size_t i = 0; i < pts->size(); ++i)
  {
    if (i > 0)
      out += '|';
    out += fmt::format("{:.7f},{:.7f}", (*pts)[i].lat, (*pts)[i].lon);
  }
  result_text_cai(ctx, out);
}

bool read_varint_cai(const unsigned char*& p, const unsigned char* end, std::int64_t& out)
{
  std::uint64_t result = 0;
  int           shift  = 0;
  while (p < end && shift <= 63)
  {
    const unsigned char byte = *p++;
    result |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
    if ((byte & 0x80) == 0)
    {
      out = static_cast<std::int64_t>(result >> 1) ^ -static_cast<std::int64_t>(result & 1);   // zigzag
      return true;
    }
    shift += 7;
  }
  return false;
}

// ---- aggregates (M1a-2): median(x), stdev(x), variance(x); NULLs are skipped.
// The values are kept in a vector (one per group) and sorted once at the end.
struct agg_values
{
  std::vector<double>* values;
};

std::vector<double>* agg_vector_cai(sqlite3_context* ctx, bool create)
{
  auto* slot = static_cast<agg_values*>(sqlite3_aggregate_context(ctx, create ? static_cast<int>(sizeof(agg_values)) : 0));
  if (slot == nullptr)
    return nullptr;
  if (slot->values == nullptr && create)
    slot->values = new std::vector<double>();
  return slot->values;
}

void agg_step_cai(sqlite3_context* ctx, int /*argc*/, sqlite3_value** argv)
{
  if (sqlite3_value_numeric_type(argv[0]) == SQLITE_NULL)
    return;
  if (auto* v = agg_vector_cai(ctx, true))
    v->push_back(sqlite3_value_double(argv[0]));
  else
    sqlite3_result_error_nomem(ctx);
}

void agg_median_final_cai(sqlite3_context* ctx)
{
  std::vector<double>* v = agg_vector_cai(ctx, false);
  if (v == nullptr || v->empty())
  {
    delete v;
    return sqlite3_result_null(ctx);
  }
  std::sort(v->begin(), v->end());
  const std::size_t n = v->size();
  sqlite3_result_double(ctx, n % 2 ? (*v)[n / 2] : ((*v)[n / 2 - 1] + (*v)[n / 2]) * 0.5);
  delete v;
}

double variance_of_cai(const std::vector<double>& v)   // sample variance (n - 1), as v3
{
  double mean = 0.0, m2 = 0.0;
  std::size_t n = 0;
  for (const double x : v)   // Welford: no rounding trouble on large values
  {
    ++n;
    const double d = x - mean;
    mean += d / static_cast<double>(n);
    m2 += d * (x - mean);
  }
  return n > 1 ? m2 / static_cast<double>(n - 1) : 0.0;
}

void agg_variance_final_cai(sqlite3_context* ctx)
{
  std::vector<double>* v = agg_vector_cai(ctx, false);
  sqlite3_result_double(ctx, v == nullptr ? 0.0 : variance_of_cai(*v));
  delete v;
}

void agg_stdev_final_cai(sqlite3_context* ctx)
{
  std::vector<double>* v = agg_vector_cai(ctx, false);
  sqlite3_result_double(ctx, v == nullptr ? 0.0 : std::sqrt(variance_of_cai(*v)));
  delete v;
}

} // namespace

// ---------------------------------------------------------------- maths

geo_point geo_destination_cai(geo_point from, double bearing_deg, double meters, double radius_m)
{
  const double d    = meters / radius_m;
  const double brg  = bearing_deg * k_d2r;
  const double lat1 = from.lat * k_d2r;
  const double lon1 = from.lon * k_d2r;
  const double lat2 = std::asin(std::sin(lat1) * std::cos(d) + std::cos(lat1) * std::sin(d) * std::cos(brg));
  double       lon2 = lon1 + std::atan2(std::sin(brg) * std::sin(d) * std::cos(lat1), std::cos(d) - std::sin(lat1) * std::sin(lat2));
  lon2              = std::fmod(lon2 + 3.0 * k_pi, 2.0 * k_pi) - k_pi;   // -180..180
  return { lat2 / k_d2r, lon2 / k_d2r };
}

geo_point geo_midpoint_cai(geo_point a, geo_point b)
{
  const double lat1 = a.lat * k_d2r, lon1 = a.lon * k_d2r;
  const double lat2 = b.lat * k_d2r;
  const double dl   = (b.lon - a.lon) * k_d2r;
  const double bx   = std::cos(lat2) * std::cos(dl);
  const double by   = std::cos(lat2) * std::sin(dl);
  const double lat  = std::atan2(std::sin(lat1) + std::sin(lat2), std::sqrt((std::cos(lat1) + bx) * (std::cos(lat1) + bx) + by * by));
  double       lon  = lon1 + std::atan2(by, std::cos(lat1) + bx);
  lon               = std::fmod(lon + 3.0 * k_pi, 2.0 * k_pi) - k_pi;
  return { lat / k_d2r, lon / k_d2r };
}

void geo_runway_frame_cai(geo_point a, geo_point b, geo_point p, double& along_m, double& across_m, double radius_m)
{
  // Flat frame at "a": x east, y north, meters.
  const double coslat = std::cos(a.lat * k_d2r);
  const auto   to_xy  = [&](geo_point q, double& x, double& y) {
    double dlon = q.lon - a.lon;
    if (dlon > 180.0)
      dlon -= 360.0;
    else if (dlon < -180.0)
      dlon += 360.0;
    x = dlon * k_d2r * radius_m * coslat;
    y = (q.lat - a.lat) * k_d2r * radius_m;
  };
  double bx = 0, by = 0, px = 0, py = 0;
  to_xy(b, bx, by);
  to_xy(p, px, py);
  const double len = std::sqrt(bx * bx + by * by);
  if (len <= 0.0)
  {
    along_m  = 0.0;
    across_m = std::sqrt(px * px + py * py);
    return;
  }
  const double ux = bx / len, uy = by / len;
  along_m  = px * ux + py * uy;
  across_m = px * uy - py * ux;   // + = right of a->b
}

bool geo_in_runway_area_cai(geo_point p, geo_point a, geo_point b, double width_m, double radius_m)
{
  double along = 0.0, across = 0.0;
  geo_runway_frame_cai(a, b, p, along, across, radius_m);
  double bx = 0.0, ignored = 0.0;
  geo_runway_frame_cai(a, b, b, bx, ignored, radius_m);   // the runway length in the same frame
  return along >= 0.0 && along <= bx && std::abs(across) <= width_m * 0.5;
}

bool geo_point_in_polygon_cai(geo_point p, const std::vector<geo_point>& poly)
{
  if (poly.size() < 3)
    return false;
  bool inside = false;
  for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
  {
    const auto& pi = poly[i];
    const auto& pj = poly[j];
    if ((pi.lon > p.lon) != (pj.lon > p.lon) && p.lat < (pj.lat - pi.lat) * (p.lon - pi.lon) / (pj.lon - pi.lon) + pi.lat)
      inside = !inside;
  }
  return inside;
}

std::vector<geo_point> geo_parse_points_cai(std::string_view text)
{
  std::vector<geo_point> out;
  std::size_t            pos = 0;
  while (pos <= text.size())
  {
    std::size_t bar = text.find('|', pos);
    if (bar == std::string_view::npos)
      bar = text.size();
    const std::string_view pair = text.substr(pos, bar - pos);
    const char*            p    = pair.data();
    const char*            end  = pair.data() + pair.size();
    double                 lat = 0.0, lon = 0.0;
    if (mx::util::parse_double_cai(p, end, lat))
    {
      while (p < end && (*p == ' ' || *p == '\t'))
        ++p;
      if (p < end && *p == ',')
      {
        ++p;
        if (mx::util::parse_double_cai(p, end, lon))
        {
          while (p < end && (*p == ' ' || *p == '\t'))
            ++p;
          if (p == end)
            out.push_back({ lat, lon });
        }
      }
    }
    if (bar >= text.size())
      break;
    pos = bar + 1;
  }
  return out;
}

std::optional<std::vector<geo_point>> geo_decode_way_cai(const unsigned char* data, std::size_t size, int nodes)
{
  std::vector<geo_point> out;
  const unsigned char*   p   = data;
  const unsigned char*   end = data + size;
  std::int64_t           lat = 0, lon = 0;
  while (nodes < 0 ? p < end : static_cast<int>(out.size()) < nodes)
  {
    std::int64_t dlat = 0, dlon = 0;
    if (!read_varint_cai(p, end, dlat) || !read_varint_cai(p, end, dlon))
      return std::nullopt;
    lat += dlat;
    lon += dlon;
    const geo_point g{ static_cast<double>(lat) * 1e-7, static_cast<double>(lon) * 1e-7 };
    if (g.lat < -90.0 || g.lat > 90.0 || g.lon < -180.0 || g.lon > 180.0)
      return std::nullopt;
    out.push_back(g);
  }
  return out;
}

// ---------------------------------------------------------------- registration

void register_mx_sql_functions_cai(sqlite3* db)
{
  struct fn_def
  {
    const char* name;
    int         args;
    void (*fn)(sqlite3_context*, int, sqlite3_value**);
    bool deterministic;
  };
  static const fn_def k_fns[] = {
    { "mx_calc_distance", 4, &fn_calc_distance_cai, true },
    { "mx_calc_distance", 5, &fn_calc_distance_cai, true },
    { "mx_bearing", 4, &fn_bearing_cai, true },
    { "mx_get_center_between_2_points", 4, &fn_center_cai, true },
    { "mx_get_point_based_on_bearing_and_length_in_meters", 4, &fn_point_bearing_length_cai, true },
    { "mx_is_plane_in_rw_area", 7, &fn_in_rw_area_cai, true },
    { "mx_is_plane_in_rw_area", 8, &fn_in_rw_area_cai, true },
    { "mx_get_shortest_distance_to_rw_vector", 6, &fn_distance_to_rw_vector_cai, true },
    { "mx_is_plane_in_airport_boundary", 3, &fn_in_airport_boundary_cai, true },
    { "mx_way_node_in_range", 6, &fn_way_node_in_range_cai, true },
    { "mx_way_pick_node", 6, &fn_way_pick_node_cai, false },   // random
    { "mx_way_pick_node", 7, &fn_way_pick_node_cai, true },    // seeded
    { "mx_parse_geom", 1, &fn_parse_geom_cai, true },
    { "mx_parse_geom", 2, &fn_parse_geom_cai, true },
  };
  for (const auto& f : k_fns)
    sqlite3_create_function(db, f.name, f.args, SQLITE_UTF8 | (f.deterministic ? SQLITE_DETERMINISTIC : 0), nullptr, f.fn, nullptr, nullptr);
  // aggregates (v3: median, stdev, variance)
  sqlite3_create_function(db, "median", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, nullptr, &agg_step_cai, &agg_median_final_cai);
  sqlite3_create_function(db, "stdev", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, nullptr, &agg_step_cai, &agg_stdev_final_cai);
  sqlite3_create_function(db, "variance", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, nullptr, &agg_step_cai, &agg_variance_final_cai);
}

} // namespace mx::db
