// =====================================================================================
// core/sim/xplane/xplane_sim.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reads the plane and the camera from X-Plane, and looks up 3D objects in the
//   library (see xplane_sim.hpp). Main thread only.
// =====================================================================================

#include "core/sim/xplane/xplane_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <string>

#include <XPLMCamera.h>
#include <XPLMDataAccess.h>
#include <XPLMUtilities.h>
#include <XPLMGraphics.h>
#include <XPLMNavigation.h>
#include <XPLMPlanes.h>
#include <XPLMScenery.h>
#if defined(XPLM400)
#include <XPLMWeather.h>

#include "core/log/log.hpp"
#endif

namespace mx::sim
{
namespace
{

// Reads a double dataref (0 when missing).
double get_double_cai(XPLMDataRef ref)
{
  return ref != nullptr ? XPLMGetDatad(ref) : 0.0;
}

// Reads a float dataref as a double (0 when missing).
double get_float_cai(XPLMDataRef ref)
{
  return ref != nullptr ? static_cast<double>(XPLMGetDataf(ref)) : 0.0;
}

// Reads an int dataref (0 when missing).
int get_int_cai(XPLMDataRef ref)
{
  return ref != nullptr ? XPLMGetDatai(ref) : 0;
}

// Counts the library entries of a virtual path.
void count_entry_cai(const char* /*path*/, void* ref)
{
  ++*static_cast<int*>(ref);
}

} // namespace


// The dataref handles and the terrain probe.
struct xplane_sim_cai::impl
{
  XPLMDataRef  lat{ nullptr };
  XPLMDataRef  lon{ nullptr };
  XPLMDataRef  elev_m{ nullptr };
  XPLMDataRef  agl_m{ nullptr };
  XPLMDataRef  true_psi{ nullptr };
  XPLMDataRef  ground_speed{ nullptr };
  XPLMDataRef  on_ground{ nullptr };
  XPLMDataRef  wing_span{ nullptr };
  XPLMDataRef  pitch{ nullptr };
  XPLMDataRef  roll{ nullptr };
  XPLMDataRef  g_normal{ nullptr };
  XPLMDataRef  sim_time{ nullptr };
  XPLMDataRef  local_time{ nullptr };   // build 79
  XPLMDataRef  zulu_time{ nullptr };
  XPLMDataRef  is_helicopter{ nullptr };   // build 42: plane type guess
  XPLMDataRef  is_seaplane{ nullptr };
  XPLMDataRef  is_airliner{ nullptr };
  XPLMDataRef  engine_type{ nullptr };
  XPLMDataRef  max_weight{ nullptr };
  XPLMProbeRef probe{ nullptr };
};

// Looks up the datarefs once, and creates the terrain probe.
xplane_sim_cai::xplane_sim_cai() : m_impl(std::make_unique<impl>())
{
  m_impl->lat          = XPLMFindDataRef("sim/flightmodel/position/latitude");
  m_impl->lon          = XPLMFindDataRef("sim/flightmodel/position/longitude");
  m_impl->elev_m       = XPLMFindDataRef("sim/flightmodel/position/elevation");
  m_impl->agl_m        = XPLMFindDataRef("sim/flightmodel/position/y_agl");
  m_impl->true_psi     = XPLMFindDataRef("sim/flightmodel/position/true_psi");
  m_impl->ground_speed = XPLMFindDataRef("sim/flightmodel/position/groundspeed");
  m_impl->on_ground    = XPLMFindDataRef("sim/flightmodel/failures/onground_any");
  m_impl->wing_span    = XPLMFindDataRef("sim/aircraft/view/acf_size_x");   // as in v3 ({wing_span})
  m_impl->pitch        = XPLMFindDataRef("sim/flightmodel/position/theta");
  m_impl->roll         = XPLMFindDataRef("sim/flightmodel/position/phi");
  m_impl->g_normal     = XPLMFindDataRef("sim/flightmodel/forces/g_nrml");
  m_impl->sim_time     = XPLMFindDataRef("sim/time/total_running_time_sec");
  m_impl->local_time   = XPLMFindDataRef("sim/time/local_time_sec");
  m_impl->zulu_time    = XPLMFindDataRef("sim/time/zulu_time_sec");
  // build 42: the plane type guess. The metadata datarefs are X-Plane 12 only (nullptr in 11).
  m_impl->is_helicopter = XPLMFindDataRef("sim/aircraft2/metadata/is_helicopter");
  m_impl->is_seaplane   = XPLMFindDataRef("sim/aircraft2/metadata/is_seaplane");
  m_impl->is_airliner   = XPLMFindDataRef("sim/aircraft2/metadata/is_airliner");
  m_impl->engine_type   = XPLMFindDataRef("sim/aircraft/prop/acf_en_type");   // int[8]
  m_impl->max_weight    = XPLMFindDataRef("sim/aircraft/weight/acf_m_max");   // kg
  m_impl->probe        = XPLMCreateProbe(xplm_ProbeY);
}

// Frees the terrain probe.
xplane_sim_cai::~xplane_sim_cai()
{
  if (m_impl && m_impl->probe != nullptr)
    XPLMDestroyProbe(m_impl->probe);
}

// Reads the plane datarefs.
plane_state xplane_sim_cai::plane_cai() const
{
  plane_state p;
  if (!m_ready)
    return p;   // the world is not loaded yet
  p.lat              = get_double_cai(m_impl->lat);
  p.lon              = get_double_cai(m_impl->lon);
  p.elev_m           = get_double_cai(m_impl->elev_m);
  p.agl_m            = get_float_cai(m_impl->agl_m);
  p.heading_deg      = get_float_cai(m_impl->true_psi);
  p.ground_speed_mps = get_float_cai(m_impl->ground_speed);
  p.on_ground        = get_int_cai(m_impl->on_ground) != 0;
  p.pitch_deg        = get_float_cai(m_impl->pitch);
  p.roll_deg         = get_float_cai(m_impl->roll);
  p.g_force          = get_float_cai(m_impl->g_normal);
  return p;
}

// Reads the camera, converts it to lat/lon, and probes the terrain under it.
camera_state xplane_sim_cai::camera_cai() const
{
  camera_state c;
  if (!m_ready)
    return c;   // the world is not loaded yet

  // step 1: the camera in X-Plane's local (OpenGL) coordinates
  XPLMCameraPosition_t cam{};
  XPLMReadCameraPosition(&cam);
  c.heading_deg = static_cast<double>(cam.heading);

  // step 2: local -> lat / lon / elevation
  XPLMLocalToWorld(cam.x, cam.y, cam.z, &c.lat, &c.lon, &c.elev_m);

  // step 3: height above the terrain under the camera
  if (m_impl->probe != nullptr)
  {
    XPLMProbeInfo_t info{};
    info.structSize = sizeof(info);
    if (XPLMProbeTerrainXYZ(m_impl->probe, static_cast<float>(cam.x), static_cast<float>(cam.y), static_cast<float>(cam.z), &info)
        == xplm_ProbeHitTerrain)
      c.agl_m = cam.y - static_cast<double>(info.locationY);
  }
  return c;
}

// Reads the wing span. Same dataref and same use as v3's {wing_span} (taken as meters,
// with no conversion). To confirm in X-Plane: the C172 should give about 11.
double xplane_sim_cai::sim_time_sec_cai() const
{
  if (!m_ready)
    return 0.0;
  return get_float_cai(m_impl->sim_time);
}

std::optional<sim_interface_cai::time_of_day> xplane_sim_cai::time_of_day_cai() const
{
  if (!m_ready || m_impl->local_time == nullptr || m_impl->zulu_time == nullptr)
    return std::nullopt;
  return time_of_day{ get_float_cai(m_impl->local_time), get_float_cai(m_impl->zulu_time) };
}

// build 91: see xplane_sim.hpp
bool probe_ground_two_step_cai(void* probe, double lat, double lon, double& elev_m, bool* is_wet)
{
  if (probe == nullptr)
    return false;
  auto lmbda_probe_from = [probe, lat, lon](double start_m, XPLMProbeInfo_t& info) {
    double x = 0.0, y = 0.0, z = 0.0;
    XPLMWorldToLocal(lat, lon, start_m, &x, &y, &z);
    info            = XPLMProbeInfo_t{};
    info.structSize = sizeof(info);
    return XPLMProbeTerrainXYZ(static_cast<XPLMProbeRef>(probe), static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), &info) ==
           xplm_ProbeHitTerrain;
  };
  XPLMProbeInfo_t info{};
  if (!lmbda_probe_from(k_probe_start_m, info))   // step 1: from above any terrain (FIXES E1)
    return false;
  double out_lat = 0.0, out_lon = 0.0, first = 0.0;
  XPLMLocalToWorld(info.locationX, info.locationY, info.locationZ, &out_lat, &out_lon, &first);
  double second = first;
  if (lmbda_probe_from(first + k_probe_near_m, info))   // step 2: from just above that ground, at the point itself
    XPLMLocalToWorld(info.locationX, info.locationY, info.locationZ, &out_lat, &out_lon, &second);
  LOG_TRACE(objects, "probe {:.6f}, {:.6f}: {:.2f} m (the first probe {:.2f} m)", lat, lon, second, first);
  elev_m = second;
  if (is_wet != nullptr)
    *is_wet = info.is_wet != 0;
  return true;
}

bool xplane_sim_cai::place_plane_cai(double lat, double lon, std::optional<double> elev_m, double heading_deg, double speed_mps)
{
  if (!m_ready)
    return false;
  double elev = 0.0;
  if (elev_m)
    elev = *elev_m;
  else
  {
    if (!probe_ground_two_step_cai(m_impl->probe, lat, lon, elev))   // build 91: two steps
      return false;   // the scenery there is not loaded: the caller offers the airport or the elevation
    elev += 0.5;
  }
  XPLMPlaceUserAtLocation(lat, lon, static_cast<float>(elev), static_cast<float>(heading_deg), static_cast<float>(elev_m ? speed_mps : 0.0));
  return true;
}

std::optional<terrain_sample> xplane_sim_cai::terrain_at_cai(double lat, double lon) const
{
  if (!m_ready || m_impl->probe == nullptr)
    return std::nullopt;
  terrain_sample sample;   // build 91: two steps
  if (!probe_ground_two_step_cai(m_impl->probe, lat, lon, sample.elev_m, &sample.is_wet))
    return std::nullopt;
  return sample;
}

void xplane_sim_cai::set_paused_cai(bool paused)
{
  if (!m_ready)
    return;
  static XPLMDataRef    paused_ref = XPLMFindDataRef("sim/time/paused");
  static XPLMCommandRef toggle     = XPLMFindCommand("sim/operation/pause_toggle");
  const bool            now_paused = paused_ref != nullptr && XPLMGetDatai(paused_ref) != 0;
  if (now_paused != paused && toggle != nullptr)
    XPLMCommandOnce(toggle);
}

bool xplane_sim_cai::place_at_airport_cai(const std::string& icao)
{
  if (!m_ready)
    return false;
  XPLMPlaceUserAtAirport(icao.c_str());
  return true;
}

// 108: X-Plane's own GPS / FMS (device 0: the pilot's side). Add-on FMCs may not take it.
bool xplane_sim_cai::load_fms_cai(const std::string& fms_text)
{
#if defined(XPLM410)
  if (!m_ready || fms_text.empty())
    return false;
  XPLMLoadFMSFlightPlan(0, fms_text.c_str(), static_cast<unsigned int>(fms_text.size()));
  return true;
#else
  (void)fms_text;
  return false;
#endif
}

// 111 fix2: "Always track real date and time" resets any time a plugin sets
bool xplane_sim_cai::stop_real_time_cai()
{
  static XPLMDataRef real_ref = XPLMFindDataRef("sim/time/use_system_time");
  if (!m_ready || real_ref == nullptr || XPLMGetDatai(real_ref) == 0 || !XPLMCanWriteDataRef(real_ref))
    return false;
  XPLMSetDatai(real_ref, 0);
  return true;
}

// 109 (111 fix1: as v3 did it): the date (0-based days, 0..364), then Zulu moved by the difference
// between the wanted and the current local time (local_time_sec can only be read); X-Plane works
// out the local time from Zulu
bool xplane_sim_cai::set_date_time_cai(int day_of_year, double sec, bool zulu)
{
  const double local_sec = sec;
  constexpr double   k_day_sec = 86400.0;
  static XPLMDataRef date_ref  = XPLMFindDataRef("sim/time/local_date_days");
  static XPLMDataRef local_ref = XPLMFindDataRef("sim/time/local_time_sec");
  static XPLMDataRef zulu_ref  = XPLMFindDataRef("sim/time/zulu_time_sec");
  if (!m_ready || date_ref == nullptr || local_ref == nullptr || zulu_ref == nullptr || !XPLMCanWriteDataRef(date_ref) || !XPLMCanWriteDataRef(zulu_ref))
    return false;
  const double local_now = static_cast<double>(XPLMGetDataf(local_ref));
  const double zulu_now  = static_cast<double>(XPLMGetDataf(zulu_ref));
  XPLMSetDatai(date_ref, std::clamp(day_of_year - 1, 0, 364));
  // 111 fix3: a Zulu time is set as it is; a local one moves Zulu by the difference (as v3)
  double zulu_new = zulu ? std::clamp(sec, 0.0, k_day_sec - 1.0) : zulu_now + (std::clamp(local_sec, 0.0, k_day_sec - 1.0) - local_now);
  while (zulu_new < 0.0)
    zulu_new += k_day_sec;
  while (zulu_new >= k_day_sec)
    zulu_new -= k_day_sec;
  XPLMSetDataf(zulu_ref, static_cast<float>(zulu_new));
  return true;
}

// 114: the weather (as v3): a value is text, "1.,2.,3." for an array (floats or ints)
namespace
{
std::vector<float> weather_numbers_cai(const std::string& text)
{
  std::vector<float> numbers;
  std::size_t        from = 0;
  while (from <= text.size())
  {
    const std::size_t comma = text.find(',', from);
    const std::string part  = text.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
    char*             end   = nullptr;
    const float       value = std::strtof(part.c_str(), &end);
    if (end != part.c_str())
      numbers.push_back(value);
    if (comma == std::string::npos)
      break;
    from = comma + 1;
  }
  return numbers;
}

std::string weather_text_of_cai(XPLMDataRef ref)
{
  const XPLMDataTypeID types = XPLMGetDataRefTypes(ref);
  if ((types & xplmType_FloatArray) != 0)
  {
    const int          size = XPLMGetDatavf(ref, nullptr, 0, 0);
    std::vector<float> values(static_cast<std::size_t>(std::max(size, 0)));
    if (size > 0)
      XPLMGetDatavf(ref, values.data(), 0, size);
    std::string text;
    for (std::size_t each = 0; each < values.size(); ++each)
      text += fmt::format("{}{}", each == 0 ? "" : ",", values[each]);
    return text;
  }
  if ((types & xplmType_IntArray) != 0)
  {
    const int        size = XPLMGetDatavi(ref, nullptr, 0, 0);
    std::vector<int> values(static_cast<std::size_t>(std::max(size, 0)));
    if (size > 0)
      XPLMGetDatavi(ref, values.data(), 0, size);
    std::string text;
    for (std::size_t each = 0; each < values.size(); ++each)
      text += fmt::format("{}{}", each == 0 ? "" : ",", values[each]);
    return text;
  }
  if ((types & xplmType_Float) != 0)
    return fmt::format("{}", XPLMGetDataf(ref));
  if ((types & xplmType_Double) != 0)
    return fmt::format("{}", XPLMGetDatad(ref));
  if ((types & xplmType_Int) != 0)
    return fmt::format("{}", XPLMGetDatai(ref));
  return {};
}

bool set_weather_dataref_cai(XPLMDataRef ref, const std::string& text)
{
  if (ref == nullptr || !XPLMCanWriteDataRef(ref))
    return false;
  auto numbers = weather_numbers_cai(text);
  if (numbers.empty())
    return false;
  const XPLMDataTypeID types = XPLMGetDataRefTypes(ref);
  if ((types & xplmType_FloatArray) != 0)
  {
    const int size = std::min(XPLMGetDatavf(ref, nullptr, 0, 0), static_cast<int>(numbers.size()));
    if (size > 0)
      XPLMSetDatavf(ref, numbers.data(), 0, size);
    return size > 0;
  }
  if ((types & xplmType_IntArray) != 0)
  {
    std::vector<int> whole;
    for (const float value : numbers)
      whole.push_back(static_cast<int>(value));
    const int size = std::min(XPLMGetDatavi(ref, nullptr, 0, 0), static_cast<int>(whole.size()));
    if (size > 0)
      XPLMSetDatavi(ref, whole.data(), 0, size);
    return size > 0;
  }
  if ((types & xplmType_Float) != 0)
    XPLMSetDataf(ref, numbers.front());
  else if ((types & xplmType_Double) != 0)
    XPLMSetDatad(ref, static_cast<double>(numbers.front()));
  else if ((types & xplmType_Int) != 0)
    XPLMSetDatai(ref, static_cast<int>(numbers.front()));
  else
    return false;
  return true;
}
} // namespace

mx::weather::dataref_values xplane_sim_cai::read_weather_cai() const
{
  mx::weather::dataref_values values;
  if (!m_ready)
    return values;
  for (const auto& name : mx::weather::weather_dataref_names_cai())
    if (XPLMDataRef ref = XPLMFindDataRef(name.c_str()); ref != nullptr)
      if (auto text = weather_text_of_cai(ref); !text.empty())
        values.emplace_back(name, std::move(text));
  LOG_INFO("sim: weather read: {} datarefs", values.size());
  return values;
}

bool xplane_sim_cai::apply_weather_cai(const mx::weather::dataref_values& values, int change_mode)
{
  if (!m_ready)
    return false;
  int failed = 0;
  for (const auto& [name, text] : values)
    if (name != mx::weather::k_change_mode_dataref && name != mx::weather::k_update_now_dataref && !set_weather_dataref_cai(XPLMFindDataRef(name.c_str()), text))
    {
      ++failed;
      LOG_WARN("sim: weather: {} could not be set", name);
    }
  XPLMDataRef mode_ref = XPLMFindDataRef(mx::weather::k_change_mode_dataref);
  if (!set_weather_dataref_cai(mode_ref, std::to_string(std::clamp(change_mode, 0, mx::weather::k_change_mode_count - 1))))
    ++failed;
  XPLMDataRef now_ref = XPLMFindDataRef(mx::weather::k_update_now_dataref);
  if (!set_weather_dataref_cai(now_ref, "1"))
    ++failed;
  return failed == 0;
}

// 112 fix5: the date alone (0-based days)
bool xplane_sim_cai::set_date_cai(int day_of_year)
{
  static XPLMDataRef date_ref = XPLMFindDataRef("sim/time/local_date_days");
  if (!m_ready || date_ref == nullptr || !XPLMCanWriteDataRef(date_ref))
    return false;
  XPLMSetDatai(date_ref, std::clamp(day_of_year - 1, 0, 364));
  return true;
}

// 112 fix5: the clock alone, a tick after the date (so local_time_sec has the new date's offset):
// Zulu as it is, or moved by the difference between the wanted and the current local time (v3)
bool xplane_sim_cai::set_clock_cai(double sec, bool zulu)
{
  constexpr double   k_day_sec = 86400.0;
  static XPLMDataRef local_ref = XPLMFindDataRef("sim/time/local_time_sec");
  static XPLMDataRef zulu_ref  = XPLMFindDataRef("sim/time/zulu_time_sec");
  if (!m_ready || local_ref == nullptr || zulu_ref == nullptr || !XPLMCanWriteDataRef(zulu_ref))
    return false;
  const double local_now = static_cast<double>(XPLMGetDataf(local_ref));
  const double zulu_now  = static_cast<double>(XPLMGetDataf(zulu_ref));
  double       zulu_new  = zulu ? std::clamp(sec, 0.0, k_day_sec - 1.0) : zulu_now + (std::clamp(sec, 0.0, k_day_sec - 1.0) - local_now);
  while (zulu_new < 0.0)
    zulu_new += k_day_sec;
  while (zulu_new >= k_day_sec)
    zulu_new -= k_day_sec;
  LOG_INFO("sim: clock: local {:.0f} s, Zulu {:.0f} s (offset {:+.1f} h) -> Zulu {:.0f} s", local_now, zulu_now, (local_now - zulu_now) / 3600.0, zulu_new);
  XPLMSetDataf(zulu_ref, static_cast<float>(zulu_new));
  return true;
}

// 109: the payload (m_fixed) and the fuel, shared over the tanks by acf_tank_rat (never more
// than the plane holds)
bool xplane_sim_cai::set_weights_cai(std::optional<double> payload_kg, std::optional<double> fuel_kg)
{
  constexpr int      k_tanks    = 9;
  static XPLMDataRef fixed_ref  = XPLMFindDataRef("sim/flightmodel/weight/m_fixed");
  static XPLMDataRef fuel_ref   = XPLMFindDataRef("sim/flightmodel/weight/m_fuel");
  static XPLMDataRef ratio_ref  = XPLMFindDataRef("sim/aircraft/overflow/acf_tank_rat");
  static XPLMDataRef max_ref    = XPLMFindDataRef("sim/aircraft/weight/acf_m_fuel_tot");
  if (!m_ready)
    return false;
  bool done = true;
  if (payload_kg)
  {
    if (fixed_ref != nullptr && XPLMCanWriteDataRef(fixed_ref))
      XPLMSetDataf(fixed_ref, static_cast<float>(std::max(0.0, *payload_kg)));
    else
      done = false;
  }
  if (fuel_kg)
  {
    float ratios[k_tanks]{};
    const int read  = ratio_ref != nullptr ? XPLMGetDatavf(ratio_ref, ratios, 0, k_tanks) : 0;
    float     total = 0.0f;
    for (int tank = 0; tank < read; ++tank)
      total += std::max(0.0f, ratios[tank]);
    const double most = max_ref != nullptr ? static_cast<double>(XPLMGetDataf(max_ref)) : *fuel_kg;
    const double load = std::clamp(*fuel_kg, 0.0, most > 0.0 ? most : *fuel_kg);
    if (fuel_ref != nullptr && XPLMCanWriteDataRef(fuel_ref) && total > 0.0f)
    {
      float tanks[k_tanks]{};
      for (int tank = 0; tank < read; ++tank)
        tanks[tank] = static_cast<float>(load * std::max(0.0f, ratios[tank]) / total);
      XPLMSetDatavf(fuel_ref, tanks, 0, read);
    }
    else
      done = false;
  }
  return done;
}

double xplane_sim_cai::wing_span_m_cai() const
{
  if (!m_ready)
    return 0.0;
  return get_float_cai(m_impl->wing_span);
}

// build 42: the plane type from its datarefs.
//   helicopter (metadata) -> helos
//   engine 4 / 5 (jet)     -> heavy_airliner above k_heavy_kg, airliner above k_airliner_kg or
//                             metadata "airliner", else jets
//   engine 2 / 8 (turbine) -> turboprops
//   else (piston, electric)-> props, prop_floats for a seaplane
std::string xplane_sim_cai::plane_name_cai() const
{
  static constexpr int k_text_max = 260;   // static: the lambda uses it without a capture
  auto lmbda_text = [](const char* name) -> std::string {
    const XPLMDataRef ref = XPLMFindDataRef(name);
    if (ref == nullptr)
      return {};
    char      buffer[k_text_max + 1] = {};
    const int got  = XPLMGetDatab(ref, buffer, 0, k_text_max);
    std::string text(buffer, static_cast<std::size_t>(std::max(0, std::min(got, k_text_max))));
    if (const auto end = text.find('\0'); end != std::string::npos)   // the text ends at the first 0
      text.resize(end);
    return text;
  };
  std::string name = lmbda_text("sim/aircraft/view/acf_ui_name");
  if (name.empty())
    name = lmbda_text("sim/aircraft/view/acf_descrip");
  const std::string icao = lmbda_text("sim/aircraft/view/acf_ICAO");
  if (name.empty())
    return icao;
  return icao.empty() || name.find(icao) != std::string::npos ? name : name + " (" + icao + ")";
}

std::string xplane_sim_cai::plane_type_guess_cai() const
{
  constexpr double k_heavy_kg    = 200000.0;
  constexpr double k_airliner_kg = 50000.0;
  // build 76: no wait for "ready" (the scenery): the plane's datarefs are valid once it is
  // loaded, and X-Plane sends "plane loaded" before the scenery is loaded
  if (get_int_cai(m_impl->is_helicopter) != 0)
    return "helos";
  if (m_impl->engine_type == nullptr)
    return {};
  int engine = 0;
  if (XPLMGetDatavi(m_impl->engine_type, &engine, 0, 1) != 1)
    return {};
  const double max_kg = get_float_cai(m_impl->max_weight);
  if (engine == 4 || engine == 5)
  {
    if (max_kg > k_heavy_kg)
      return "heavy_airliner";
    if (max_kg > k_airliner_kg || get_int_cai(m_impl->is_airliner) != 0)
      return "airliner";
    return "jets";
  }
  if (engine == 2 || engine == 8)
    return "turboprops";
  return get_int_cai(m_impl->is_seaplane) != 0 ? "prop_floats" : "props";
}

std::string xplane_sim_cai::metar_cai(const std::string& icao) const
{
#if defined(XPLM400)
  if (icao.empty())
    return {};
  XPLMFixedString150_t out{};
  XPLMGetMETARForAirport(icao.c_str(), &out);
  out.buffer[sizeof(out.buffer) - 1] = '\0';
  return std::string(out.buffer);
#else
  (void)icao;
  return {};
#endif
}

// 116 fix4: the sim's date (local_date_days is 0-based)
std::optional<int> xplane_sim_cai::day_of_year_cai() const
{
  static XPLMDataRef date_ref = XPLMFindDataRef("sim/time/local_date_days");
  if (!m_ready || date_ref == nullptr)
    return std::nullopt;
  return XPLMGetDatai(date_ref) + 1;
}

// 116 fix3: the weather around the plane (XPLMGetWeatherAtLocation: "only within the surrounding
// region"); the lowest wind layer; meters/sec -> kt
std::optional<sim_interface_cai::surface_wind> xplane_sim_cai::region_wind_cai() const
{
#if defined(XPLM400)
  if (!m_ready)
    return std::nullopt;
  const auto plane = plane_cai();
  XPLMWeatherInfo_t info{};
  info.structSize = sizeof(info);
  XPLMGetWeatherAtLocation(plane.lat, plane.lon, 0.0, &info);
  constexpr double k_kt_per_ms = 1.943844;
  const auto&      lowest      = info.wind_layers[0];
  if (lowest.alt_msl < -1000.0f)   // not defined
    return std::nullopt;
  surface_wind wind;
  wind.dir_deg  = static_cast<int>(std::lround(std::fmod(static_cast<double>(lowest.direction) + 360.0, 360.0)));
  wind.speed_kt = std::max(0, static_cast<int>(std::lround(static_cast<double>(lowest.speed) * k_kt_per_ms)));
  return wind;
#else
  return std::nullopt;
#endif
}

// build 50: X-Plane's own variation (the same as its instruments show).
std::optional<double> xplane_sim_cai::magnetic_variation_cai(double lat, double lon) const
{
#if defined(XPLM300)
  return static_cast<double>(XPLMGetMagneticVariation(lat, lon));
#else
  (void)lat;
  (void)lon;
  return std::nullopt;
#endif
}

// True when the path is a virtual path in X-Plane's library.
bool xplane_sim_cai::find_virtual_cai(const std::string& virtual_path) const
{
  // The lookup position only matters for regional library entries; the plane's position
  // is the most useful place to ask.
  const plane_state p     = plane_cai();
  int               count = 0;
  XPLMLookupObjects(virtual_path.c_str(), static_cast<float>(p.lat), static_cast<float>(p.lon), count_entry_cai, &count);
  return count > 0;
}

} // namespace mx::sim
