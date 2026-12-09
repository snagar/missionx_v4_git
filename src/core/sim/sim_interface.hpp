#pragma once
// =====================================================================================
// core/sim/sim_interface.hpp
// Developer: Snagar.Dev
//
// Role:
//   The boundary between Mission-X and the simulator. Everything outside core/sim/
//   reads the sim through this interface, never through XPLM. This lets the same code
//   run inside X-Plane (core/sim/xplane) and in the test app and tests (core/sim/fake).
//
// Types:
//   plane_state     - the user's plane: position, height, heading, speed, on ground.
//   camera_state    - the camera (the pilot's eye, or the outside view).
//   sim_interface_cai - what any sim must give.
//
// Functions (sim_interface_cai):
//   plane_cai()       - the plane right now.
//   camera_cai()      - the camera right now.
//   wing_span_m_cai() - the plane's wing span in meters (used by plus_wing_span).
//   is_live_cai()     - true inside X-Plane; false in the fake sim (the Designer then
//                       disables "use plane / camera position" only if it wants to).
//
// Flow:
//   plugin start -> xplane_sim_cai (main thread only)  |  test app -> fake_sim_cai
//   -> passed by reference to the Designer and the engine
// Rule:
//   The X-Plane version may only be called on the main thread (CODING_STANDARD 9).
// =====================================================================================

namespace mx::sim
{

// plane_state
// Role: the user's plane at one moment.
struct plane_state
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double elev_m{ 0.0 };            // above sea level
  double agl_m{ 0.0 };             // above ground
  double heading_deg{ 0.0 };       // true heading
  double ground_speed_mps{ 0.0 };
  bool   on_ground{ false };
};

// camera_state
// Role: the camera at one moment.
struct camera_state
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double elev_m{ 0.0 };            // above sea level
  double agl_m{ 0.0 };             // above ground (terrain probe under the camera)
  double heading_deg{ 0.0 };
};

// sim_interface_cai
// Role: what any sim must give to Mission-X.
class sim_interface_cai
{
public:
  virtual ~sim_interface_cai() = default;

  // The plane right now.
  virtual plane_state plane_cai() const = 0;

  // The camera right now.
  virtual camera_state camera_cai() const = 0;

  // The plane's wing span in meters.
  virtual double wing_span_m_cai() const = 0;

  // True inside X-Plane; false in the fake sim.
  virtual bool is_live_cai() const = 0;
};

} // namespace mx::sim
