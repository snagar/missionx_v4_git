#pragma once
// =====================================================================================
// core/sim/xplane/xplane_objects.hpp
// Developer: Snagar.Dev
//
// Role:
//   X-Plane's objects behind object_backend_cai: XPLMLookupObjects for library paths,
//   XPLMLoadObjectAsync, XPLMCreateInstance, terrain probes for the ground height.
//   After a scenery shift the scene places every instance again.
//   Plugin target only; main thread only.
// =====================================================================================

#include <map>
#include <memory>

#include "core/sim/object_backend.hpp"

namespace mx::sim
{

// xplane_objects_cai
// Role: see the file comment.
class xplane_objects_cai : public object_backend_cai
{
public:
  xplane_objects_cai();
  ~xplane_objects_cai() override;
  xplane_objects_cai(const xplane_objects_cai&)            = delete;
  xplane_objects_cai& operator=(const xplane_objects_cai&) = delete;

  void       load_cai(const std::string& file, bool is_virtual) override;
  load_state state_cai(const std::string& file) const override;
  int        create_cai(const std::string& file, const world_pose& pose) override;
  void       move_cai(int instance, const world_pose& pose) override;
  void       destroy_cai(int instance) override;
  void       unload_all_cai() override;
  std::optional<double> ground_elev_m_cai(double lat, double lon) const override;

  struct impl;   // public so the load callback can reach it

private:
  std::unique_ptr<impl> m_impl;
};

} // namespace mx::sim
