// =====================================================================================
// core/generate/next_leg_service.cpp
// Developer: Snagar.Dev
// build 82: see next_leg_service.hpp.
// =====================================================================================

#include "core/generate/next_leg_service.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <utility>

#include <fmt/format.h>

#include "core/log/log.hpp"
#include "core/util/http.hpp"

namespace mx::generate
{

inline constexpr int k_wait_poll_ms = 5;   // wait_cai() looks this often

const char* next_leg_mode_key_cai(next_leg_mode mode)
{
  return mode == next_leg_mode::after_done ? "after_done" : "prefetch";
}

std::optional<next_leg_mode> next_leg_mode_from_key_cai(std::string_view key)
{
  if (key == "prefetch")
    return next_leg_mode::prefetch;
  if (key == "after_done")
    return next_leg_mode::after_done;
  return std::nullopt;
}

bool should_build_next_leg_cai(next_leg_mode mode, double distance_to_target_nm, double leg_length_nm, bool leg_done)
{
  if (leg_done)
    return true;
  if (mode == next_leg_mode::after_done)
    return false;
  const double start_at_nm = std::min(k_prefetch_nm, std::max(0.0, leg_length_nm) * 0.5);
  return distance_to_target_nm <= start_at_nm;
}

next_leg_service_cai::next_leg_service_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain)
  : m_sources(std::move(sources)), m_terrain(std::move(terrain)), m_board(board)
{
}

next_leg_service_cai::~next_leg_service_cai()
{
  m_cancel = true;
  join_cai();
}

void next_leg_service_cai::join_cai()
{
  if (m_worker.joinable())
    m_worker.join();
}

bool next_leg_service_cai::start_cai(next_leg_request request)
{
  {
    const std::lock_guard<std::mutex> lock(m_mutex);
    if (m_state != next_leg_state::idle)
    {
      LOG_WARN("generate: leg {} not started: a job is {}", request.state.leg_index + 1,
               m_state == next_leg_state::running ? "running" : "waiting to be taken");
      return false;
    }
  }
  join_cai();   // the last worker has finished (state is idle): free its thread
  const std::uint64_t job_id =
    m_board.begin_job_cai(fmt::format("Building leg {} of {}", request.state.leg_index + 1, request.state.leg_count), true);
  {
    const std::lock_guard<std::mutex> lock(m_mutex);
    m_state      = next_leg_state::running;
    m_result.reset();
    m_job_id     = job_id;
    m_started_at = m_board.now_sec_cai();
  }
  m_cancel = false;
  LOG_INFO("generate: leg {} of {} ({}) started, seed {}", request.state.leg_index + 1, request.state.leg_count,
           leg_role_label_cai(request.step.role), request.seed);
  m_worker = std::thread([this, job_id, moved = std::move(request)]() mutable { run_cai(std::move(moved), job_id); });
  return true;
}

void next_leg_service_cai::run_cai(next_leg_request request, std::uint64_t job_id)
{
  std::mt19937 rng(request.seed);
  auto         lmbda_cancel = [this, job_id]() { return m_cancel.load() || m_board.job_cancelled_cai(job_id) || util::http_stopping_cai(); };
  auto         lmbda_stage  = [this, job_id](const std::string& stage) { m_board.job_stage_cai(job_id, stage); };

  // 102 fix5: a hospital has a helipad: OSM's, or X-Plane's near it
  pad_check_fn lmbda_has_pad;
  if (m_features)
    lmbda_has_pad = [this](const place& hospital) {
      if (hospital.pad_at)
        return true;
      const auto around = m_features(hospital.lat, hospital.lon, k_hospital_pad_search_m);
      return std::any_of(around.helipads.begin(), around.helipads.end(), [&](const helipad_area& pad) {
        return engine::distance_m_cai({ hospital.lat, hospital.lon }, pad.at) <= k_hospital_pad_search_m;
      });
    };
  target_result found = find_leg_target_cai(request.step, request.state, m_sources, rng, lmbda_stage, lmbda_cancel, m_terrain, lmbda_has_pad);
  // build 89: what the leg's scene must keep off (runways, helipads, ramps)
  if (found.target && !found.cancelled && m_features)
  {
    lmbda_stage("Checking the airport around the target");
    found.features = m_features(found.target->lat, found.target->lon, k_features_radius_m);
  }

  next_leg_state end_state = next_leg_state::ready;
  if (found.cancelled)
    end_state = next_leg_state::cancelled;
  else if (!found.target)
    end_state = next_leg_state::failed;

  const int leg_number = request.state.leg_index + 1;
  if (end_state == next_leg_state::ready)
    m_board.end_job_cai(job_id, true, fmt::format("Leg {}: {} ({:.1f} s)", leg_number, found.summary, found.elapsed_ms / 1000.0));
  else if (end_state == next_leg_state::cancelled)
    m_board.end_job_cai(job_id, true, fmt::format("Leg {}: cancelled", leg_number));
  else
    m_board.end_job_cai(job_id, false, fmt::format("Leg {}: no place found", leg_number));

  const std::lock_guard<std::mutex> lock(m_mutex);
  m_result = std::move(found);
  m_state  = end_state;
}

next_leg_state next_leg_service_cai::state_cai() const
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  return m_state;
}

double next_leg_service_cai::running_sec_cai() const
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  return m_state == next_leg_state::running ? std::max(0.0, m_board.now_sec_cai() - m_started_at) : 0.0;
}

std::optional<target_result> next_leg_service_cai::take_result_cai()
{
  std::optional<target_result> taken;
  {
    const std::lock_guard<std::mutex> lock(m_mutex);
    if (m_state == next_leg_state::idle || m_state == next_leg_state::running)
      return std::nullopt;
    taken = std::move(m_result);
    m_result.reset();
    m_state = next_leg_state::idle;
  }
  join_cai();
  return taken;
}

void next_leg_service_cai::cancel_cai()
{
  m_cancel = true;
}

bool next_leg_service_cai::wait_cai(double max_sec)
{
  const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(max_sec);
  while (state_cai() == next_leg_state::running)
  {
    if (std::chrono::steady_clock::now() >= until)
      return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(k_wait_poll_ms));
  }
  return true;
}

} // namespace mx::generate
