#pragma once
// =====================================================================================
// core/generate/next_leg_service.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: builds the next leg on a worker thread while the pilot flies (v3:
//   exec_generate_mission_thread). One job at a time. The job shows on the status bar
//   ("Building leg 2", its stage, the time so far, Cancel); Cancel there, cancel_cai() or the
//   plugin stopping ends it between steps and stops a web request at once.
//   When to start (should_build_next_leg_cai), as the pilot chose before Generate:
//     prefetch   (default) - k_prefetch_nm before the target, or half the leg when it is shorter
//     after_done (opt-in)  - only once the current leg's tasks are done; the deck shows
//                            "Getting your next call..." with the time and Cancel meanwhile
//   build 82 finds the leg's target; build 84 adds the leg's contents.
//
// Functions:
//   should_build_next_leg_cai(), next_leg_mode_key_cai() / next_leg_mode_from_key_cai()
//   next_leg_service_cai: start_cai(), state_cai(), running_sec_cai(), take_result_cai(),
//                         cancel_cai(), wait_cai()
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "core/generate/leg_target.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/recipe.hpp"
#include "core/util/status_board.hpp"

namespace mx::generate
{

inline constexpr double k_prefetch_nm = 5.0;   // start building the next leg this far from the target

enum class next_leg_mode
{
  prefetch,     // in the background, before the target (default)
  after_done,   // only after the current leg is done (opt-in)
};

const char*                  next_leg_mode_key_cai(next_leg_mode mode);
std::optional<next_leg_mode> next_leg_mode_from_key_cai(std::string_view key);

// Time to start building the next leg?
bool should_build_next_leg_cai(next_leg_mode mode, double distance_to_target_nm, double leg_length_nm, bool leg_done);

struct next_leg_request
{
  leg_step     step;
  build_state  state;
  std::uint32_t seed{ 0 };   // the random pick; saved with the mission so a checkpoint builds the same leg
};

enum class next_leg_state
{
  idle,
  running,
  ready,       // a target was found
  failed,      // nothing found (the deck asks: back to start, or end here)
  cancelled,
};

class next_leg_service_cai
{
public:
  // terrain (build 83): the landing-spot checks (main_thread_terrain_cai in the plugin); empty = none
  next_leg_service_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain = {});
  ~next_leg_service_cai();
  next_leg_service_cai(const next_leg_service_cai&)            = delete;
  next_leg_service_cai& operator=(const next_leg_service_cai&) = delete;

  // build 89: reads the runways, helipads and ramps around a target found (on the worker)
  void set_features_cai(features_fn features) { m_features = std::move(features); }

  // False when a job is running or a result has not been taken yet.
  bool start_cai(next_leg_request request);
  [[nodiscard]] next_leg_state state_cai() const;
  // seconds the running job has run (0 when none): the deck's "time so far"
  [[nodiscard]] double running_sec_cai() const;
  // The finished job's result (ready / failed / cancelled); the service is idle again after.
  std::optional<target_result> take_result_cai();
  void                         cancel_cai();
  // tests: waits until no job runs, at most max_sec; true when it finished
  bool wait_cai(double max_sec);

private:
  void run_cai(next_leg_request request, std::uint64_t job_id);
  void join_cai();

  place_sources               m_sources;
  terrain_fn                  m_terrain;
  features_fn                 m_features;   // build 89
  util::status_board_cai&     m_board;
  mutable std::mutex          m_mutex;
  std::thread                 m_worker;
  std::atomic<bool>           m_cancel{ false };
  next_leg_state              m_state{ next_leg_state::idle };
  std::optional<target_result> m_result;
  std::uint64_t               m_job_id{ 0 };
  double                      m_started_at{ 0.0 };   // board time
};

} // namespace mx::generate
