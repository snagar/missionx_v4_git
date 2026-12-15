// =====================================================================================
// core/sim/xplane/xplane_objects.cpp
// Developer: Snagar.Dev
//
// Role:
//   X-Plane objects (see xplane_objects.hpp).
//
// Flow (load):
//   library path -> XPLMLookupObjects -> the first real file -> XPLMLoadObjectAsync
//   real path    -> XPLMLoadObjectAsync
//   callback     -> ready (or failed when X-Plane gives no object)
//   Instances are placed in local coordinates; when X-Plane shifts them (new scenery
//   area, XPLM_MSG_SCENERY_LOADED) the scene places them again (scene_cai::refresh_visible_cai, in batches).
//   XPLMInstanceSetAutoShift is not used: it needs a newer X-Plane (SDK 4.2).
//   A load request lives in a shared_ptr, so a callback that arrives after the
//   backend was destroyed finds a "dead" flag and only releases the object.
// =====================================================================================

#include "core/sim/xplane/xplane_objects.hpp"

#include <XPLMGraphics.h>
#include <XPLMInstance.h>
#include <XPLMScenery.h>

#include "core/log/log.hpp"
#include "core/sim/xplane/xplane_sim.hpp"   // k_probe_start_m

namespace mx::sim
{
namespace
{

struct load_request
{
  std::string    file;
  XPLMObjectRef  object{ nullptr };
  load_state     state{ load_state::loading };
  bool           dead{ false };   // the backend is gone: release on arrival
};

void first_path_cai(const char* path, void* ref)
{
  auto* out = static_cast<std::string*>(ref);
  if (out->empty())
    *out = path;
}

void loaded_cai(XPLMObjectRef object, void* ref)
{
  auto* holder = static_cast<std::shared_ptr<load_request>*>(ref);
  auto  req    = *holder;
  delete holder;
  if (req->dead)
  {
    if (object != nullptr)
      XPLMUnloadObject(object);
    return;
  }
  req->object = object;
  req->state  = object != nullptr ? load_state::ready : load_state::failed;
  if (object == nullptr)
    LOG_WARN("objects: X-Plane could not load {}", req->file);
  else
    LOG_INFO("objects: loaded {}", req->file);
}

} // namespace

struct xplane_objects_cai::impl
{
  std::map<std::string, std::shared_ptr<load_request>> loads;
  std::map<int, XPLMInstanceRef>                       instances;
  int                                                  next{ 0 };
  XPLMProbeRef                                         probe{ nullptr };
};

xplane_objects_cai::xplane_objects_cai() : m_impl(std::make_unique<impl>())
{
  m_impl->probe = XPLMCreateProbe(xplm_ProbeY);
}

xplane_objects_cai::~xplane_objects_cai()
{
  for (auto& [id, inst] : m_impl->instances)
    XPLMDestroyInstance(inst);
  m_impl->instances.clear();
  unload_all_cai();
  if (m_impl->probe != nullptr)
    XPLMDestroyProbe(m_impl->probe);
}

void xplane_objects_cai::load_cai(const std::string& file, bool is_virtual)
{
  if (m_impl->loads.count(file) != 0)
    return;
  auto req  = std::make_shared<load_request>();
  req->file = file;
  m_impl->loads[file] = req;

  std::string real = file;
  if (is_virtual)
  {
    real.clear();
    XPLMLookupObjects(file.c_str(), 0.0f, 0.0f, first_path_cai, &real);
    if (real.empty())
    {
      req->state = load_state::failed;
      LOG_WARN("objects: library path not found: {}", file);
      return;
    }
  }
  XPLMLoadObjectAsync(real.c_str(), loaded_cai, new std::shared_ptr<load_request>(req));
}

load_state xplane_objects_cai::state_cai(const std::string& file) const
{
  const auto it = m_impl->loads.find(file);
  return it == m_impl->loads.end() ? load_state::not_requested : it->second->state;
}

int xplane_objects_cai::create_cai(const std::string& file, const world_pose& pose)
{
  const auto it = m_impl->loads.find(file);
  if (it == m_impl->loads.end() || it->second->state != load_state::ready)
    return 0;
  const char*     no_datarefs[] = { nullptr };
  XPLMInstanceRef inst          = XPLMCreateInstance(it->second->object, no_datarefs);
  if (inst == nullptr)
    return 0;
  m_impl->instances[++m_impl->next] = inst;
  move_cai(m_impl->next, pose);
  return m_impl->next;
}

void xplane_objects_cai::move_cai(int instance, const world_pose& pose)
{
  const auto it = m_impl->instances.find(instance);
  if (it == m_impl->instances.end())
    return;
  double x = 0.0, y = 0.0, z = 0.0;
  XPLMWorldToLocal(pose.lat, pose.lon, pose.elev_m, &x, &y, &z);
  XPLMDrawInfo_t info{};
  info.structSize = sizeof(info);
  info.x          = static_cast<float>(x);
  info.y          = static_cast<float>(y);
  info.z          = static_cast<float>(z);
  info.heading    = static_cast<float>(pose.heading_deg);
  info.pitch      = static_cast<float>(pose.pitch_deg);
  info.roll       = static_cast<float>(pose.roll_deg);
  XPLMInstanceSetPosition(it->second, &info, nullptr);
}

void xplane_objects_cai::destroy_cai(int instance)
{
  const auto it = m_impl->instances.find(instance);
  if (it == m_impl->instances.end())
    return;
  XPLMDestroyInstance(it->second);
  m_impl->instances.erase(it);
}

void xplane_objects_cai::unload_all_cai()
{
  for (auto& [file, req] : m_impl->loads)
  {
    if (req->state == load_state::loading)
      req->dead = true;   // the callback releases it
    else if (req->object != nullptr)
      XPLMUnloadObject(req->object);
  }
  m_impl->loads.clear();
}

std::optional<double> xplane_objects_cai::ground_elev_m_cai(double lat, double lon) const
{
  if (m_impl->probe == nullptr)
    return std::nullopt;
  // Start high above the point: a probe that starts under the terrain (sea level, under
  // high ground such as Amman at ~770 m) can miss (FIXES E1).
  double x = 0.0, y = 0.0, z = 0.0;
  XPLMWorldToLocal(lat, lon, k_probe_start_m, &x, &y, &z);
  XPLMProbeInfo_t info{};
  info.structSize = sizeof(info);
  if (XPLMProbeTerrainXYZ(m_impl->probe, static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), &info) != xplm_ProbeHitTerrain)
    return std::nullopt;
  double out_lat = 0.0, out_lon = 0.0, elev = 0.0;
  XPLMLocalToWorld(info.locationX, info.locationY, info.locationZ, &out_lat, &out_lon, &elev);
  return elev;
}

} // namespace mx::sim
