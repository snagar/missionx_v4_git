// =====================================================================================
// core/sim/xplane/xplane_sim.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reads the plane and the camera from X-Plane, and looks up 3D objects in the
//   library (see xplane_sim.hpp). Main thread only.
// =====================================================================================

#include "core/sim/xplane/xplane_sim.hpp"

#include <XPLMCamera.h>
#include <XPLMDataAccess.h>
#include <XPLMGraphics.h>
#include <XPLMPlanes.h>
#include <XPLMScenery.h>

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

bool xplane_sim_cai::place_plane_cai(double lat, double lon, std::optional<double> elev_m, double heading_deg, double speed_mps)
{
  if (!m_ready)
    return false;
  double elev = 0.0;
  if (elev_m)
    elev = *elev_m;
  else
  {
    double x = 0.0, y = 0.0, z = 0.0;
    XPLMWorldToLocal(lat, lon, k_probe_start_m, &x, &y, &z);   // from above (FIXES E1)
    XPLMProbeInfo_t info{};
    info.structSize = sizeof(info);
    if (m_impl->probe == nullptr
        || XPLMProbeTerrainXYZ(m_impl->probe, static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), &info) != xplm_ProbeHitTerrain)
      return false;   // the scenery there is not loaded: the caller offers the airport or the elevation
    double out_lat = 0.0, out_lon = 0.0;
    XPLMLocalToWorld(info.locationX, info.locationY, info.locationZ, &out_lat, &out_lon, &elev);
    elev += 0.5;
  }
  XPLMPlaceUserAtLocation(lat, lon, static_cast<float>(elev), static_cast<float>(heading_deg), static_cast<float>(elev_m ? speed_mps : 0.0));
  return true;
}

bool xplane_sim_cai::place_at_airport_cai(const std::string& icao)
{
  if (!m_ready)
    return false;
  XPLMPlaceUserAtAirport(icao.c_str());
  return true;
}

double xplane_sim_cai::wing_span_m_cai() const
{
  if (!m_ready)
    return 0.0;
  return get_float_cai(m_impl->wing_span);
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
