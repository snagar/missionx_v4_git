// =====================================================================================
// core/objects/preview_service.cpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object preview's worker thread (see preview_service.hpp).
// =====================================================================================

#include "core/objects/preview_service.hpp"

#include <algorithm>

#include <chrono>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::objects
{
namespace fs = std::filesystem;

preview_service_cai::preview_service_cai(resolver_fn worker_resolver)
  : m_worker_resolver(std::move(worker_resolver)), m_thread([this] { loop_cai(); })
{
}

preview_service_cai::~preview_service_cai()
{
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stop = true;
  }
  m_wake.notify_all();
  if (m_thread.joinable())
    m_thread.join();
}

int preview_service_cai::client_cai()
{
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_next_client++;
}

std::uint64_t preview_service_cai::request_cai(int client, preview_request request)
{
  std::uint64_t generation = 0;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    generation        = m_next_generation++;
    LOG_TRACE(objects, "client {} asks #{}: '{}' real '{}' {}x{} yaw {:.0f} pitch {:.0f} zoom {:.2f}{}", client, generation, request.file,
              mx::util::to_utf8_cai(request.real), request.width, request.height, request.view.yaw_deg, request.view.pitch_deg, request.view.zoom,
              request.pick_px ? " (double-click)" : "");
    if (m_pending.count(client) != 0)
      LOG_TRACE(objects, "client {}: #{} replaced before it started", client, m_pending[client].generation);
    m_pending[client] = job{ client, generation, std::move(request) };   // replaces one not started
    m_latest[client]  = generation;
  }
  m_wake.notify_one();
  return generation;
}

std::string preview_service_cai::stage_cai(int client)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  const auto                  it = m_stage.find(client);
  return it == m_stage.end() ? std::string{} : it->second;
}

void preview_service_cai::set_stage_cai(int client, std::string stage)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  m_stage[client] = std::move(stage);
}

std::optional<preview_result> preview_service_cai::take_result_cai(int client)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  const auto                  it = m_results.find(client);
  if (it == m_results.end())
    return std::nullopt;
  preview_result r = std::move(it->second);
  m_results.erase(it);
  return r;
}

void preview_service_cai::loop_cai()
{
  while (true)
  {
    job j;
    {
      std::unique_lock<std::mutex> lock(m_mutex);
      m_wake.wait(lock, [this] { return m_stop || !m_pending.empty(); });
      if (m_stop)
        return;
      j = std::move(m_pending.begin()->second);
      m_pending.erase(m_pending.begin());
    }
    preview_result r = work_cai(j);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stage[j.client].clear();
    if (m_latest[j.client] == j.generation)
      m_results[j.client] = std::move(r);
    else
      LOG_TRACE(objects, "client {}: #{} done but dropped (#{} asked since)", j.client, j.generation, m_latest[j.client]);
  }
}

fs::path preview_service_cai::find_file_cai(const preview_request& r) const
{
  std::error_code ec;
  auto lmbda_ok = [&](const fs::path& p) { return !p.empty() && fs::is_regular_file(p, ec); };
  if (lmbda_ok(r.real))
    return r.real;
  if (m_worker_resolver && !r.file.empty())
    if (const auto p = m_worker_resolver(r.file); lmbda_ok(p))
      return p;
  const fs::path rel = mx::util::from_utf8_cai(r.file);
  if (!r.mission_dir.empty())
  {
    if (lmbda_ok(r.mission_dir / "obj" / rel))
      return r.mission_dir / "obj" / rel;
    if (lmbda_ok(r.mission_dir / rel))
      return r.mission_dir / rel;
  }
  if (lmbda_ok(rel))
    return rel;
  return {};
}

std::shared_ptr<const obj8_result> preview_service_cai::load_cai(const fs::path& file)
{
  const auto key = mx::util::to_utf8_cai(file.lexically_normal());
  for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
    if (it->first == key)
    {
      m_cache.splice(m_cache.begin(), m_cache, it);   // most recent first
      return m_cache.front().second;
    }
  auto loaded = std::make_shared<const obj8_result>(read_obj8_cai(file));
  m_cache.emplace_front(key, loaded);
  while (m_cache.size() > k_preview_cache_size)
    m_cache.pop_back();
  return loaded;
}

preview_result preview_service_cai::work_cai(const job& j)
{
  preview_result r;
  r.generation = j.generation;
  r.view       = j.request.view;

  using steady    = std::chrono::steady_clock;
  auto lmbda_ms   = [](steady::time_point t0) { return std::chrono::duration<double, std::milli>(steady::now() - t0).count(); };

  // step 1: the file
  set_stage_cai(j.client, "finding the file");
  auto       t0   = steady::now();
  const auto file = find_file_cai(j.request);
  if (file.empty())
  {
    LOG_TRACE(objects, "#{} '{}': not found ({:.1f} ms)", j.generation, j.request.file, lmbda_ms(t0));
    r.error = "not found: not in X-Plane's libraries, not in the mission folder";
    return r;
  }
  r.real_file = file;
  LOG_TRACE(objects, "#{} '{}' -> {} ({:.1f} ms)", j.generation, j.request.file, mx::util::to_utf8_cai(file), lmbda_ms(t0));

  // step 2: the mesh (from the cache when it was read before)
  set_stage_cai(j.client, "reading " + mx::util::to_utf8_cai(file.filename()));
  t0             = steady::now();
  const auto obj = load_cai(file);
  if (!obj->ok)
  {
    LOG_TRACE(objects, "#{} {}: {}", j.generation, mx::util::to_utf8_cai(file.filename()), obj->error);
    r.error = obj->error;
    return r;
  }
  LOG_TRACE(objects, "#{} {}: {} triangles, {} LODs, texture '{}' ({:.1f} ms, cache {})", j.generation, mx::util::to_utf8_cai(file.filename()),
            obj->mesh.triangle_count_cai(), obj->mesh.lod_count, obj->mesh.texture, lmbda_ms(t0), m_cache.size());
  const auto& mesh = obj->mesh;

  // step 3: a double-click: zoom in on the point under it
  if (j.request.pick_px)
    if (const auto hit = pick_mesh_cai(mesh, r.view, j.request.width, j.request.height, j.request.pick_px->first, j.request.pick_px->second))
    {
      r.view.target = *hit;
      r.view.zoom   = std::clamp(r.view.zoom * k_preview_pick_zoom, k_preview_zoom_min, k_preview_zoom_max);
    }

  // step 4: the picture and what the pane shows under it
  set_stage_cai(j.client, "drawing");
  t0              = steady::now();
  r.image         = render_mesh_cai(mesh, r.view, j.request.width, j.request.height);
  LOG_TRACE(objects, "#{} drawn {}x{} in {:.1f} ms", j.generation, j.request.width, j.request.height, lmbda_ms(t0));
  r.ok            = true;
  r.triangles     = mesh.triangle_count_cai();
  r.size_m        = { mesh.max[0] - mesh.min[0], mesh.max[1] - mesh.min[1], mesh.max[2] - mesh.min[2] };
  r.texture       = mesh.texture;
  r.lod_count     = mesh.lod_count;
  r.has_animation = mesh.has_animation;
  return r;
}

} // namespace mx::objects
