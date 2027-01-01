#pragma once
// =====================================================================================
// core/util/loop_gears.hpp
// Developer: Snagar.Dev
//
// Role: build 112: how often the plugin's one logic loop runs ("gears"). Normally once a second;
//       whoever needs it faster holds a gear for a while: "fast" (twice a second) for special
//       actions and tasks, "every frame" for a short window (a worker waiting for the main thread;
//       later: a touchdown). The loop returns next_interval_cai() to X-Plane (its next call).
//
//   hold_cai()           - keep at least this gear until "until_sec" (a later hold extends it).
//   gear_cai()           - the gear now (the fastest held one; normal when none).
//   next_interval_cai()  - 1.0, 0.5 or -1 (X-Plane: -1 = the next frame).
//
// Moving objects will get their own frame loop later (not this one).
// =====================================================================================

#include <array>

namespace mx::util
{

enum class loop_gear
{
  normal      = 0,   // once a second
  fast        = 1,   // twice a second
  every_frame = 2,
};

inline constexpr float k_gear_normal_sec = 1.0f;
inline constexpr float k_gear_fast_sec   = 0.5f;

class loop_gears_cai
{
public:
  void hold_cai(loop_gear gear, double until_sec)
  {
    auto& until = m_until[static_cast<std::size_t>(gear)];
    if (until_sec > until)
      until = until_sec;
  }

  [[nodiscard]] loop_gear gear_cai(double now_sec) const
  {
    if (now_sec < m_until[static_cast<std::size_t>(loop_gear::every_frame)])
      return loop_gear::every_frame;
    if (now_sec < m_until[static_cast<std::size_t>(loop_gear::fast)])
      return loop_gear::fast;
    return loop_gear::normal;
  }

  [[nodiscard]] float next_interval_cai(double now_sec) const
  {
    switch (gear_cai(now_sec))
    {
      case loop_gear::every_frame: return -1.0f;
      case loop_gear::fast:        return k_gear_fast_sec;
      case loop_gear::normal:      break;
    }
    return k_gear_normal_sec;
  }

private:
  std::array<double, 3> m_until{ 0.0, 0.0, 0.0 };
};

} // namespace mx::util
