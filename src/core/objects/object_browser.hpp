#pragma once
// =====================================================================================
// core/objects/object_browser.hpp
// Developer: Snagar.Dev
//
// Role:
//   The model behind the 3D object browser window (step 14a): the packs, what each one
//   offers, loaded when the user opens it. No UI and no XPLM.
//
// Flow (opening a pack, request_cai):
//   library.txt         -> read now (fast): the exported .obj virtual names
//   no library, cached  -> the cached .obj list (the folder did not change)
//   no library          -> a worker thread scans the folder for .obj files; the window
//                          shows "searching... N found" and can cancel; update_cai()
//                          (main thread, each frame) takes the result and stores it in
//                          the cache.
//   The result becomes a folder tree (tree_node) for the window.
//
// Search (build 25): set_filter_cai() filters every pack, opened or not: each pack's
// "filtered" tree keeps only the objects whose path has every word of the search
// (case-insensitive), k_browser_max_matches at most in all. search_all_cai() loads, in the
// background and one at a time, the packs not loaded yet (library packs: their
// library.txt; others: the cache, else a scan), so the search reaches them too.
// Library packs are read on a worker thread too (X-Plane's own library.txt files are big).
//
// Functions:
//   set_root_cai()      - the X-Plane folder: lists the packs again.
//   request_cai()       - load pack i (see the flow); does nothing when loaded / loading.
//   cancel_cai()        - stops a running scan (the pack goes back to "not loaded").
//   update_cai()        - takes finished scans (main thread).
//   file_of_cai()       - the real .obj file for an entry (for the preview, step 14b).
// =====================================================================================

#include <atomic>
#include <deque>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/objects/object_library.hpp"

namespace mx::objects
{

// The most matching objects a search shows (all packs together).
inline constexpr std::size_t k_browser_max_matches = 500;

// A folder in the tree: sub-folders by name, and the objects in it (name, full path).
struct tree_node
{
  std::map<std::string, tree_node>                 folders;
  std::vector<std::pair<std::string, std::string>> objects;
  std::size_t                                      count{ 0 };   // objects in this folder and below
};

// Builds the tree of '/'-separated paths.
tree_node build_tree_cai(const std::vector<std::string>& paths);

// The search words, in lower case ("Police  CAR" -> "police", "car").
std::vector<std::string> search_words_cai(const std::string& text);
// True when the lower-case path has every word.
bool path_matches_cai(const std::string& lower_path, const std::vector<std::string>& words);

enum class pack_load { not_loaded, loading, loaded };

// What a load (worker thread) brings back.
struct pack_load_result
{
  std::vector<std::string>           paths;
  std::map<std::string, std::string> real_of;
  bool                               scanned{ false };   // a scan of physical files (goes to the cache)
};

// pack_state
// Role: one pack and what was loaded for it.
struct pack_state
{
  scenery_pack                       pack;
  pack_load                          load{ pack_load::not_loaded };
  std::vector<std::string>           paths;     // virtual names (library) or relative files
  std::vector<std::string>           lower;     // the same in lower case (search)
  std::map<std::string, std::string> real_of;   // library: virtual -> real file (in the pack)
  tree_node                          tree;
  tree_node                          filtered;  // the search's matches (empty without a search)
  std::size_t                        matches{ 0 };
  std::atomic<bool>                  cancel{ false };
  std::atomic<int>                   found{ 0 };
  std::future<pack_load_result>      job;
};

// object_browser_cai
// Role: see the file comment.
class object_browser_cai
{
public:
  explicit object_browser_cai(std::filesystem::path cache_file);
  ~object_browser_cai();
  object_browser_cai(const object_browser_cai&)            = delete;
  object_browser_cai& operator=(const object_browser_cai&) = delete;

  void                         set_root_cai(const std::filesystem::path& xplane_root);
  const std::filesystem::path& root_cai() const { return m_root; }

  std::size_t       size_cai() const { return m_packs.size(); }
  const pack_state& pack_cai(std::size_t i) const { return *m_packs[i]; }

  void request_cai(std::size_t i);
  void cancel_cai(std::size_t i);
  void update_cai();

  // The real .obj file of "path" in pack i (a virtual name or a relative file).
  std::filesystem::path file_of_cai(std::size_t i, const std::string& path) const;

  // Search: the filter ("" = none), its totals, and loading the packs not loaded yet.
  void               set_filter_cai(const std::string& text);
  const std::string& filter_cai() const { return m_filter; }
  bool               filter_active_cai() const { return !m_words.empty(); }
  std::size_t        total_matches_cai() const { return m_total_matches; }
  bool               more_matches_cai() const { return m_more_matches; }
  void               search_all_cai();
  void               stop_search_cai();
  bool               searching_cai() const { return !m_search_queue.empty() || m_search_running; }
  int                search_done_cai() const { return m_search_done; }
  int                search_total_cai() const { return m_search_total; }

private:
  void stop_all_cai();
  void finish_cai(pack_state& p, pack_load_result result);
  void refilter_cai();

  std::filesystem::path                    m_root;
  object_cache_cai                         m_cache;
  std::vector<std::unique_ptr<pack_state>> m_packs;

  std::string              m_filter;
  std::vector<std::string> m_words;
  std::size_t              m_total_matches{ 0 };
  bool                     m_more_matches{ false };
  std::deque<std::size_t>  m_search_queue;
  std::size_t              m_search_pack{ 0 };   // the pack the search loads now
  bool                     m_search_running{ false };
  int                      m_search_done{ 0 };
  int                      m_search_total{ 0 };
};

} // namespace mx::objects
