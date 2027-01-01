#pragma once
// =====================================================================================
// core/util/clocks.hpp
// Developer: Snagar.Dev
//
// Role: build 113: the two clocks, by name.
//   sim clock (sim_interface::sim_time_sec_cai): X-Plane seconds; stops while X-Plane is paused
//     or loading. For what belongs to the flight: task timers, countdowns, messages, the start
//     time's read-back, the settle wait after loading.
//   os clock (os_clock_sec_cai below): the computer's seconds; always runs. For what belongs to
//     the pilot or the computer: the "Get ready" card, status lines, network timeouts, the
//     loop's timing log, give-up limits (so nothing waits forever while paused).
//
//   settle_gate_cai: after X-Plane loads a plane or scenery, "settling" for some sim seconds
//     (v3 waited about 5 s): starts, moves and the time wait until it is over.
// =====================================================================================

#include <chrono>

namespace mx::util
{

// the computer's monotonic clock, in seconds (its zero is not meaningful: use differences)
inline double os_clock_sec_cai()
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline constexpr double k_default_settle_sec = 4.0;   // sim seconds after a load
inline constexpr double k_settle_give_up_sec = 30.0;  // os seconds: never wait longer (paused, stuck)

class settle_gate_cai
{
public:
  // X-Plane loaded a plane or scenery (sim and os clocks now)
  void loaded_cai(double sim_sec, double os_sec)
  {
    m_loaded_sim = sim_sec;
    m_loaded_os  = os_sec;
    m_waiting    = true;
  }
  // true while X-Plane settles (sim seconds since the load < settle_sec), never past the
  // give-up limit on the os clock
  [[nodiscard]] bool settling_cai(double sim_sec, double os_sec, double settle_sec = k_default_settle_sec)
  {
    if (!m_waiting)
      return false;
    if (sim_sec - m_loaded_sim >= settle_sec || os_sec - m_loaded_os >= k_settle_give_up_sec)
      m_waiting = false;
    return m_waiting;
  }

private:
  bool   m_waiting{ false };
  double m_loaded_sim{ 0.0 };
  double m_loaded_os{ 0.0 };
};

} // namespace mx::util
