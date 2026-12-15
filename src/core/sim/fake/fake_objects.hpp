#pragma once
// =====================================================================================
// core/sim/fake/fake_objects.hpp
// Developer: Snagar.Dev
//
// Role:
//   An object backend in memory for the tests and the test app: loads finish on the
//   next finish_loads_cai() (or at once with m_instant), instances are kept in a map.
// =====================================================================================

#include <map>
#include <set>

#include "core/sim/object_backend.hpp"

namespace mx::sim
{

// fake_objects_cai
// Role: objects in memory (see the file comment).
class fake_objects_cai : public object_backend_cai
{
public:
  void load_cai(const std::string& file, bool /*is_virtual*/) override
  {
    if (m_loads.count(file) == 0)
      m_loads[file] = m_failing.count(file) != 0 ? load_state::failed : (m_instant ? load_state::ready : load_state::loading);
  }
  load_state state_cai(const std::string& file) const override
  {
    const auto it = m_loads.find(file);
    return it == m_loads.end() ? load_state::not_requested : it->second;
  }
  int create_cai(const std::string& file, const world_pose& pose) override
  {
    if (state_cai(file) != load_state::ready)
      return 0;
    m_instances[++m_next] = { file, pose };
    return m_next;
  }
  void move_cai(int instance, const world_pose& pose) override
  {
    if (auto it = m_instances.find(instance); it != m_instances.end())
      it->second.second = pose;
  }
  void destroy_cai(int instance) override { m_instances.erase(instance); }
  void unload_all_cai() override { m_loads.clear(); }
  std::optional<double> ground_elev_m_cai(double /*lat*/, double /*lon*/) const override { return m_ground_m; }

  // Test helpers.
  void finish_loads_cai()
  {
    for (auto& [f, s] : m_loads)
      if (s == load_state::loading)
        s = load_state::ready;
  }

  bool                                                    m_instant{ true };
  std::optional<double>                                   m_ground_m{ 100.0 };   // nullopt = the probe misses
  std::set<std::string>                                   m_failing;
  std::map<std::string, load_state>                       m_loads;
  std::map<int, std::pair<std::string, world_pose>>       m_instances;
  int                                                     m_next{ 0 };
};

} // namespace mx::sim
