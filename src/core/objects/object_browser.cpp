// =====================================================================================
// core/objects/object_browser.cpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object browser model (see object_browser.hpp).
// =====================================================================================

#include "core/objects/object_browser.hpp"

#include <algorithm>
#include <cctype>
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
      if (slash > start)   // "a//b" or "/a": no empty folder (fix5)
      {
        node = &node->folders[full.substr(start, slash - start)];
        ++node->count;
      }
      start = slash + 1;
    }
  }
  return root;
}

std::vector<std::string> search_words_cai(const std::string& text)
{
  std::vector<std::string> words;
  std::string              w;
  for (const char c : text)
  {
    if (c == ' ' || c == '\t')
    {
      if (!w.empty())
        words.push_back(std::move(w));
      w.clear();
    }
    else
      w.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  if (!w.empty())
    words.push_back(std::move(w));
  return words;
}

bool path_matches_cai(const std::string& lower_path, const std::vector<std::string>& words)
{
  for (const auto& w : words)
    if (lower_path.find(w) == std::string::npos)
      return false;
  return true;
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
  m_search_queue.clear();
  m_search_running = false;
  for (auto& p : m_packs)
  {
    p->cancel = true;
    if (p->job.valid())
      p->job.wait();   // a scan stops at the next file; a library read ends soon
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
  refilter_cai();
}

void object_browser_cai::finish_cai(pack_state& p, pack_load_result result)
{
  p.paths   = std::move(result.paths);
  p.real_of = std::move(result.real_of);
  p.lower.clear();
  p.lower.reserve(p.paths.size());
  for (const auto& path : p.paths)
  {
    std::string l = path;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    p.lower.push_back(std::move(l));
  }
  p.tree = build_tree_cai(p.paths);
  p.load = pack_load::loaded;
}

void object_browser_cai::request_cai(std::size_t i)
{
  if (i >= m_packs.size())
    return;
  auto& p = *m_packs[i];
  if (p.load != pack_load::not_loaded)
    return;

  // step 1: no library and in the cache: at once (a list already made)
  if (!p.pack.has_library)
    if (auto cached = m_cache.get_cai(p.pack.folder))
    {
      pack_load_result r;
      r.paths = std::move(*cached);
      finish_cai(p, std::move(r));
      refilter_cai();
      return;
    }

  // step 2: a worker thread: library.txt (big for X-Plane's own), or a scan for .obj files
  p.cancel = false;
  p.found  = 0;
  p.load   = pack_load::loading;
  const fs::path folder      = p.pack.folder;
  const bool     has_library = p.pack.has_library;
  pack_state*    raw         = &p;   // lives until stop_all_cai() waited for the job
  p.job = std::async(std::launch::async, [folder, has_library, raw] {
    pack_load_result r;
    if (has_library)
    {
      for (auto& e : read_library_cai(folder / "library.txt"))
      {
        r.real_of[e.virtual_path] = e.real_file;
        r.paths.push_back(e.virtual_path);
      }
    }
    else
    {
      r.paths   = scan_obj_files_cai(folder, raw->cancel, raw->found);
      r.scanned = true;
    }
    return r;
  });
}

void object_browser_cai::cancel_cai(std::size_t i)
{
  if (i < m_packs.size())
    m_packs[i]->cancel = true;
}

void object_browser_cai::update_cai()
{
  // step 1: finished loads
  bool stored  = false;
  bool changed = false;
  for (std::size_t i = 0; i < m_packs.size(); ++i)
  {
    auto& p = *m_packs[i];
    if (p.load != pack_load::loading || !p.job.valid())
      continue;
    if (p.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      continue;
    auto result = p.job.get();
    if (m_search_running && i == m_search_pack)
    {
      m_search_running = false;
      ++m_search_done;
    }
    if (p.cancel)
    {
      p.load = pack_load::not_loaded;   // cancelled: open it again to load it
      continue;
    }
    LOG_TRACE(objects, "browser: '{}' loaded: {} objects{}", p.pack.name, result.paths.size(), result.scanned ? " (scanned)" : "");
    if (result.scanned)
    {
      m_cache.put_cai(p.pack.folder, result.paths);
      stored = true;
    }
    finish_cai(p, std::move(result));
    changed = true;
  }
  if (stored)
    m_cache.save_cai();

  // step 2: the search loads the next pack (one at a time)
  while (!m_search_running && !m_search_queue.empty())
  {
    const std::size_t i = m_search_queue.front();
    m_search_queue.pop_front();
    if (i >= m_packs.size() || m_packs[i]->load == pack_load::loaded)
    {
      ++m_search_done;
      continue;
    }
    if (m_packs[i]->load == pack_load::not_loaded)
      request_cai(i);
    if (m_packs[i]->load == pack_load::loaded)   // from the cache: done at once
    {
      ++m_search_done;
      changed = true;
      continue;
    }
    m_search_pack    = i;
    m_search_running = true;
  }
  if (changed)
    refilter_cai();
}

void object_browser_cai::set_filter_cai(const std::string& text)
{
  m_filter = text;
  m_words  = search_words_cai(text);
  LOG_TRACE(objects, "browser: search '{}' ({} words)", text, m_words.size());
  refilter_cai();
}

void object_browser_cai::search_all_cai()
{
  if (searching_cai())
    return;
  m_search_queue.clear();
  m_search_done  = 0;
  m_search_total = 0;
  for (std::size_t i = 0; i < m_packs.size(); ++i)
    if (m_packs[i]->load != pack_load::loaded)
    {
      m_search_queue.push_back(i);
      ++m_search_total;
    }
}

void object_browser_cai::stop_search_cai()
{
  m_search_queue.clear();
  if (m_search_running && m_search_pack < m_packs.size())
    m_packs[m_search_pack]->cancel = true;   // a scan stops; update_cai() takes it back
  m_search_total = m_search_done;
}

void object_browser_cai::refilter_cai()
{
  m_total_matches = 0;
  m_more_matches  = false;
  for (auto& pp : m_packs)
  {
    auto& p = *pp;
    p.filtered = {};
    p.matches  = 0;
    if (m_words.empty() || p.load != pack_load::loaded)
      continue;
    std::vector<std::string> hits;
    for (std::size_t k = 0; k < p.paths.size(); ++k)
    {
      if (!path_matches_cai(p.lower[k], m_words))
        continue;
      if (m_total_matches >= k_browser_max_matches)
      {
        m_more_matches = true;
        break;
      }
      hits.push_back(p.paths[k]);
      ++m_total_matches;
    }
    p.matches  = hits.size();
    p.filtered = build_tree_cai(hits);
  }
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
