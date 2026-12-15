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
// Functions:
//   set_root_cai()      - the X-Plane folder: lists the packs again.
//   request_cai()       - load pack i (see the flow); does nothing when loaded / loading.
//   cancel_cai()        - stops a running scan (the pack goes back to "not loaded").
//   update_cai()        - takes finished scans (main thread).
//   file_of_cai()       - the real .obj file for an entry (for the preview, step 14b).
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/objects/object_library.hpp"

namespace mx::objects
{

// A folder in the tree: sub-folders by name, and the objects in it (name, full path).
struct tree_node
{
  std::map<std::string, tree_node>                 folders;
  std::vector<std::pair<std::string, std::string>> objects;
  std::size_t                                      count{ 0 };   // objects in this folder and below
};

// Builds the tree of '/'-separated paths.
tree_node build_tree_cai(const std::vector<std::string>& paths);

enum class pack_load { not_loaded, loading, loaded };

// pack_state
// Role: one pack and what was loaded for it.
struct pack_state
{
  scenery_pack                       pack;
  pack_load                          load{ pack_load::not_loaded };
  std::vector<std::string>           paths;     // virtual names (library) or relative files
  std::map<std::string, std::string> real_of;   // library: virtual -> real file (in the pack)
  tree_node                          tree;
  std::atomic<bool>                  cancel{ false };
  std::atomic<int>                   found{ 0 };
  std::future<std::vector<std::string>> scan;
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

private:
  void stop_all_cai();
  void finish_cai(pack_state& p, std::vector<std::string> paths);

  std::filesystem::path                    m_root;
  object_cache_cai                         m_cache;
  std::vector<std::unique_ptr<pack_state>> m_packs;
};

} // namespace mx::objects
