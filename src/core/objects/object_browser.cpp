// =====================================================================================
// core/objects/object_browser.cpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object browser model (see object_browser.hpp).
// =====================================================================================

#include "core/objects/object_browser.hpp"

#include <chrono>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::objects
{
namespace fs = std::filesystem;

tree_node build_tree_cai(const std::vector<std::string>& paths)
{
  tree_node root;
  for (const auto& full : paths)
  {
    tree_node*  node  = &root;
    std::size_t start = 0;
    ++node->count;
    while (true)
    {
      const auto slash = full.find('/', start);
      if (slash == std::string::npos)
      {
        node->objects.emplace_back(full.substr(start), full);
        break;
      }
      node = &node->folders[full.substr(start, slash - start)];
      ++node->count;
      start = slash + 1;
    }
  }
  return root;
}

object_browser_cai::object_browser_cai(fs::path cache_file) : m_cache(std::move(cache_file))
{
  m_cache.load_cai();
}

object_browser_cai::~object_browser_cai()
{
  stop_all_cai();
}

void object_browser_cai::stop_all_cai()
{
  for (auto& p : m_packs)
  {
    p->cancel = true;
    if (p->scan.valid())
      p->scan.wait();   // the scan stops at the next file
  }
}

void object_browser_cai::set_root_cai(const fs::path& xplane_root)
{
  stop_all_cai();
  m_packs.clear();
  m_root = xplane_root;
  for (auto& pack : list_packs_cai(xplane_root))
  {
    auto p  = std::make_unique<pack_state>();
    p->pack = std::move(pack);
    m_packs.push_back(std::move(p));
  }
  LOG_INFO("objects: {} scenery packs in {}", m_packs.size(), mx::util::to_utf8_cai(xplane_root));
}

void object_browser_cai::finish_cai(pack_state& p, std::vector<std::string> paths)
{
  p.paths = std::move(paths);
  p.tree  = build_tree_cai(p.paths);
  p.load  = pack_load::loaded;
}

void object_browser_cai::request_cai(std::size_t i)
{
  if (i >= m_packs.size())
    return;
  auto& p = *m_packs[i];
  if (p.load != pack_load::not_loaded)
    return;

  // step 1: a library: read it now
  if (p.pack.has_library)
  {
    std::vector<std::string> paths;
    for (auto& e : read_library_cai(p.pack.folder / "library.txt"))
    {
      p.real_of[e.virtual_path] = e.real_file;
      paths.push_back(e.virtual_path);
    }
    finish_cai(p, std::move(paths));
    return;
  }

  // step 2: no library: the cache, else a scan on a worker thread
  if (auto cached = m_cache.get_cai(p.pack.folder))
  {
    finish_cai(p, std::move(*cached));
    return;
  }
  p.cancel = false;
  p.found  = 0;
  p.load   = pack_load::loading;
  const fs::path folder = p.pack.folder;
  pack_state*    raw    = &p;   // lives until stop_all_cai() waited for the scan
  p.scan                = std::async(std::launch::async, [folder, raw] { return scan_obj_files_cai(folder, raw->cancel, raw->found); });
}

void object_browser_cai::cancel_cai(std::size_t i)
{
  if (i < m_packs.size())
    m_packs[i]->cancel = true;
}

void object_browser_cai::update_cai()
{
  bool stored = false;
  for (auto& pp : m_packs)
  {
    auto& p = *pp;
    if (p.load != pack_load::loading || !p.scan.valid())
      continue;
    if (p.scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      continue;
    auto paths = p.scan.get();
    if (p.cancel)
    {
      p.load = pack_load::not_loaded;   // cancelled: open it again to scan again
      continue;
    }
    m_cache.put_cai(p.pack.folder, paths);
    finish_cai(p, std::move(paths));
    stored = true;
    LOG_INFO("objects: {} .obj files in {}", p.paths.size(), p.pack.name);
  }
  if (stored)
    m_cache.save_cai();
}

fs::path object_browser_cai::file_of_cai(std::size_t i, const std::string& path) const
{
  if (i >= m_packs.size())
    return {};
  const auto& p = *m_packs[i];
  if (p.pack.has_library)
  {
    const auto it = p.real_of.find(path);
    return it == p.real_of.end() ? fs::path{} : p.pack.folder / mx::util::from_utf8_cai(it->second);
  }
  return p.pack.folder / mx::util::from_utf8_cai(path);
}

} // namespace mx::objects
