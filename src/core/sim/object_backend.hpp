#pragma once
// =====================================================================================
// core/sim/object_backend.hpp
// Developer: Snagar.Dev
//
// Role:
//   What the scene (core/engine/scene) needs to show 3D objects: load an object file,
//   make instances of it, put them at a world position, remove them, and the ground
//   height under a point. X-Plane: xplane_objects; tests: fake_objects.
//
// Notes:
//   - Loading is asynchronous: load_cai() starts it; state_cai() tells when it is ready.
//   - "file" is what X-Plane loads: a library (virtual) path, or a real file path.
//   - Main thread only.
// =====================================================================================

#include <optional>
#include <string>

namespace mx::sim
{

enum class load_state { not_requested, loading, ready, failed };

// One placement in the world.
struct world_pose
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double elev_m{ 0.0 };        // above sea level
  double heading_deg{ 0.0 };   // true
  double pitch_deg{ 0.0 };
  double roll_deg{ 0.0 };
};

// object_backend_cai
// Role: loads objects and places instances (see the file comment).
class object_backend_cai
{
public:
  virtual ~object_backend_cai() = default;

  // Starts loading "file" (once; later calls do nothing).
  virtual void       load_cai(const std::string& file, bool is_virtual) = 0;
  virtual load_state state_cai(const std::string& file) const          = 0;

  // A new instance of a loaded object, at "pose". 0 = failed.
  virtual int  create_cai(const std::string& file, const world_pose& pose) = 0;
  virtual void move_cai(int instance, const world_pose& pose)             = 0;
  virtual void destroy_cai(int instance)                                  = 0;

  // Releases every loaded object (instances must be destroyed first).
  virtual void unload_all_cai() = 0;

  // The ground (or a building) height under a point, meters above sea level.
  virtual std::optional<double> ground_elev_m_cai(double lat, double lon) const = 0;
};

} // namespace mx::sim
