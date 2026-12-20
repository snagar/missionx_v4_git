#pragma once
// =====================================================================================
// ui/common/window_list.hpp
// Developer: Snagar.Dev
//
// Role:
//   The windows a screen may open or close, without knowing how the host shows them.
//   In X-Plane every window is its own ImgWindow and one window cannot open another
//   directly; the host (plugin or test app) fills this list with functions that do it.
//   The Designer outline's "Windows" button shows the list; the Designer opens the
//   Inspector on demand through it (FIXES D3).
//
// Functions:
//   add_cai()      - a window: id, label, "is it open?", "open / close it".
//   is_open_cai()  - false for an unknown id.
//   set_open_cai() - does nothing for an unknown id.
//   has_cai()      - true when the host added that window.
//   entries_cai()  - for the menu, in the order they were added.
//   clear_cai()    - forgets them all (before the host destroys the windows).
// =====================================================================================

#include <functional>
#include <string>
#include <vector>

namespace mx::ui
{

// window_list_cai
// Role: windows the UI may open or close (see the file comment).
class window_list_cai
{
public:
  struct entry
  {
    std::string                id;
    std::string                label;
    std::function<bool()>      is_open;
    std::function<void(bool)>  set_open;
    std::function<void()>      bring_front;   // build 54: open, on top, with keyboard focus
  };

  void add_cai(std::string id, std::string label, std::function<bool()> lmbda_is_open, std::function<void(bool)> lmbda_set_open,
               std::function<void()> lmbda_bring_front = {})
  {
    m_entries.push_back({ std::move(id), std::move(label), std::move(lmbda_is_open), std::move(lmbda_set_open), std::move(lmbda_bring_front) });
  }

  // build 54: open the window and bring it in front of the others (even when it was open)
  void bring_front_cai(const std::string& id) const
  {
    for (const auto& e : m_entries)
      if (e.id == id)
      {
        if (e.bring_front)
          e.bring_front();
        else if (e.set_open)
          e.set_open(true);
      }
  }

  bool is_open_cai(const std::string& id) const
  {
    for (const auto& e : m_entries)
      if (e.id == id && e.is_open)
        return e.is_open();
    return false;
  }

  bool has_cai(const std::string& id) const
  {
    for (const auto& e : m_entries)
      if (e.id == id)
        return true;
    return false;
  }

  void set_open_cai(const std::string& id, bool open) const
  {
    for (const auto& e : m_entries)
      if (e.id == id && e.set_open)
        e.set_open(open);
  }

  const std::vector<entry>& entries_cai() const { return m_entries; }

  // Forgets every window (the host destroys them).
  void clear_cai() { m_entries.clear(); }

private:
  std::vector<entry> m_entries;
};

} // namespace mx::ui
