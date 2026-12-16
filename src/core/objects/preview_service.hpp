#pragma once
// =====================================================================================
// core/objects/preview_service.hpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object preview's worker (step 14b-1): one thread finds the real .obj, reads
//   it, keeps the last k_preview_cache_size objects, and draws the pictures. The main
//   thread only sends requests and takes finished pictures: it never waits.
//
// Clients: each preview pane (the Inspector's, the browser's) has a client id. A new
// request replaces the client's request that has not started; a result that is not for
// the client's latest request is dropped (the user clicked another node).
//
// Finding the file (in this order):
//   1. "real" in the request (the browser knows it; the plugin asks X-Plane's library on
//      the main thread: XPLMLookupObjects);
//   2. the worker resolver (the test app: library.txt files), for a virtual path;
//   3. <mission folder>/obj/<file>, then <mission folder>/<file>, then <file> itself.
//
// Trace (Settings > General > Log level "trace", category "3D objects"): one line per
// step: the request, the file found, the read time, the triangles, the draw time, and
// each answer dropped as out of date.
//
// Functions:
//   client_cai()      - a new client id.
//   request_cai()     - draw "file" with "view" at width x height (pick_px: a double-click:
//                       the worker zooms in on that point and sends back the new view).
//   take_result_cai() - the client's finished picture, if one is ready.
// =====================================================================================

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "core/objects/obj8_reader.hpp"
#include "core/objects/soft_render.hpp"

namespace mx::objects
{

inline constexpr std::size_t k_preview_cache_size = 8;
// A double-click zooms in this much on the point clicked.
inline constexpr double k_preview_pick_zoom = 2.0;
// The pane says the worker did not answer after this many seconds.
inline constexpr double k_preview_timeout_sec = 10.0;

struct preview_request
{
  std::string                        file;          // as the mission writes it (virtual or relative)
  std::filesystem::path              real;          // set when already known ("" = find it)
  std::filesystem::path              mission_dir;   // for relative files
  preview_view                       view;
  int                                width{ 0 };
  int                                height{ 0 };
  std::optional<std::pair<int, int>> pick_px;       // a double-click at this pixel
};

struct preview_result
{
  std::uint64_t         generation{ 0 };
  bool                  ok{ false };
  std::string           error;          // why there is no picture
  preview_image         image;
  preview_view          view;           // the view drawn (after a double-click: the new one)
  std::filesystem::path real_file;
  std::size_t           triangles{ 0 };
  std::array<float, 3>  size_m{ 0.0f, 0.0f, 0.0f };   // width (x), height (y), length (z)
  std::string           texture;
  int                   lod_count{ 0 };
  bool                  has_animation{ false };
};

// preview_service_cai
// Role: see the file comment.
class preview_service_cai
{
public:
  using resolver_fn = std::function<std::filesystem::path(const std::string& virtual_path)>;

  explicit preview_service_cai(resolver_fn worker_resolver = {});
  ~preview_service_cai();
  preview_service_cai(const preview_service_cai&)            = delete;
  preview_service_cai& operator=(const preview_service_cai&) = delete;

  int                           client_cai();
  // What the worker is doing for the client now ("" = nothing): "finding the file",
  // "reading balloon.obj", "drawing". For the pane's "loading: ..." line.
  std::string                   stage_cai(int client);
  std::uint64_t                 request_cai(int client, preview_request request);
  std::optional<preview_result> take_result_cai(int client);

private:
  struct job
  {
    int             client{ 0 };
    std::uint64_t   generation{ 0 };
    preview_request request;
  };

  void                                  loop_cai();
  void                                  set_stage_cai(int client, std::string stage);
  preview_result                        work_cai(const job& j);
  std::filesystem::path                 find_file_cai(const preview_request& r) const;
  std::shared_ptr<const obj8_result>    load_cai(const std::filesystem::path& file);

  resolver_fn                                   m_worker_resolver;
  std::mutex                                    m_mutex;
  std::condition_variable                       m_wake;
  bool                                          m_stop{ false };
  int                                           m_next_client{ 1 };
  std::uint64_t                                 m_next_generation{ 1 };
  std::map<int, job>                            m_pending;   // per client: the latest request
  std::map<int, std::uint64_t>                  m_latest;    // per client: the latest generation
  std::map<int, preview_result>                 m_results;   // per client: the newest picture
  std::map<int, std::string>                    m_stage;     // per client: what the worker does now
  // the cache (worker thread only): file -> mesh, most recent first
  std::list<std::pair<std::string, std::shared_ptr<const obj8_result>>> m_cache;
  std::thread                                   m_thread;    // last: starts after the members above
};

} // namespace mx::objects
