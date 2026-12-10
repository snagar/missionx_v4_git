// =====================================================================================
// core/designer/item_ref.cpp
// Developer: Snagar.Dev
//
// Role:
//   Maps JSON paths to mission items, and results to items (see item_ref.hpp).
//
// Flow inside item_for_path_cai():
//   step 1: split the path into its parts (and undo JSON Pointer escapes)
//   step 2: walk the parts: top-level key, then legs / tasks / markers / instances
// =====================================================================================

#include "core/designer/item_ref.hpp"

#include <charconv>

namespace mx::designer
{
namespace
{

using mx::mission::io::check_result;
using mx::mission::io::load_report;
using mx::mission::io::severity;

// Splits a JSON Pointer into its parts and undoes "~1" (/) and "~0" (~).
std::vector<std::string> split_path_cai(const std::string& path)
{
  std::vector<std::string> parts;
  std::string              cur;
  bool                     started = false;

  for (std::size_t i = 0; i < path.size(); ++i)
  {
    const char c = path[i];
    if (c == '/')
    {
      if (started)
        parts.push_back(cur);
      cur.clear();
      started = true;
    }
    else if (c == '~' && i + 1 < path.size() && (path[i + 1] == '0' || path[i + 1] == '1'))
    {
      cur += path[i + 1] == '1' ? '/' : '~';
      ++i;
    }
    else
    {
      cur += c;
    }
  }
  if (started && !(parts.empty() && cur.empty()))
    parts.push_back(cur);
  return parts;
}

// Reads a list index from a path part. Empty when it is not a number.
std::optional<std::size_t> index_of_cai(const std::string& part)
{
  std::size_t v   = 0;
  const auto  res = std::from_chars(part.data(), part.data() + part.size(), v);
  if (res.ec != std::errc() || res.ptr != part.data() + part.size())
    return std::nullopt;
  return v;
}

// The leg with this id, or nullptr.
const mx::mission::leg* find_leg_cai(const mx::mission::mission& m, const std::string& id)
{
  for (const auto& l : m.flight_plan.legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

// The worse of two severities (error beats warning).
std::optional<severity> worse_cai(std::optional<severity> a, severity b)
{
  if (!a || static_cast<int>(b) < static_cast<int>(*a))   // a smaller value is worse
    return b;
  return a;
}

// True when "child" belongs to "parent" (a leg's tasks, markers and instances).
bool is_child_of_cai(const item_ref& child, const item_ref& parent)
{
  if (parent.kind != item_kind::leg || child.leg != parent.leg)
    return false;
  return child.kind == item_kind::task || child.kind == item_kind::marker ||
         (child.kind == item_kind::instance && !child.leg.empty());
}

} // namespace


// The item a JSON path belongs to. See item_ref.hpp.
item_ref item_for_path_cai(const mx::mission::mission& m, const std::string& json_path)
{
  item_ref    out;
  const auto  parts = split_path_cai(json_path);
  if (parts.empty())
    return out;

  // step 1: top-level keys
  const std::string& top = parts[0];
  if (top == "mission" || top == "format")
    out.kind = item_kind::mission_info;
  else if (top == "start")
    out.kind = item_kind::start;
  else if (top == "briefer")
    out.kind = item_kind::briefer;
  else if (top == "variables")
    out.kind = item_kind::variables;
  else if (top == "scoring")
    out.kind = item_kind::scoring;
  else if (top == "end_mission")
    out.kind = item_kind::end_mission;
  else if (top == "messages" && parts.size() >= 2 && parts[1].rfind("//", 0) != 0)
  {
    out.kind = item_kind::message;
    out.id   = parts[1];
  }
  else if (top == "objects" && parts.size() >= 2 && parts[1].rfind("//", 0) != 0)
  {
    out.kind = item_kind::object;
    out.id   = parts[1];
  }
  else if (top == "triggers" && parts.size() >= 2)
  {
    if (auto i = index_of_cai(parts[1]); i && *i < m.triggers.size())
    {
      out.kind = item_kind::trigger;
      out.id   = m.triggers[*i].id;
    }
  }
  else if (top == "instances" && parts.size() >= 2)
  {
    if (auto i = index_of_cai(parts[1]); i && *i < m.instances.size())
    {
      out.kind = item_kind::instance;
      out.id   = m.instances[*i].id;
    }
  }
  else if (top == "flight_plan" && parts.size() >= 2)
  {
    // step 2: legs and what is inside them
    if (parts[1] == "gps")
      out.kind = item_kind::gps;
    else if (parts[1] == "legs" && parts.size() >= 3)
    {
      const auto li = index_of_cai(parts[2]);
      if (!li || *li >= m.flight_plan.legs.size())
        return out;
      const auto& l = m.flight_plan.legs[*li];
      out.kind      = item_kind::leg;
      out.leg       = l.id;

      if (parts.size() >= 5)
      {
        const auto k = index_of_cai(parts[4]);
        if (parts[3] == "tasks" && k && *k < l.tasks.size())
        {
          out.kind = item_kind::task;
          out.id   = l.tasks[*k].id;
        }
        else if (parts[3] == "markers" && k && *k < l.markers.size())
        {
          out.kind  = item_kind::marker;
          out.index = *k;
        }
        else if (parts[3] == "instances" && k && *k < l.instances.size())
        {
          out.kind = item_kind::instance;
          out.id   = l.instances[*k].id;
        }
      }
    }
  }
  return out;
}

// True when the item is still in the mission. See item_ref.hpp.
bool item_exists_cai(const mx::mission::mission& m, const item_ref& item)
{
  switch (item.kind)
  {
    case item_kind::none:
    case item_kind::mission_info:
    case item_kind::start:
    case item_kind::variables:
    case item_kind::gps:
    case item_kind::briefer:       // optional sections: the inspector offers to add them
    case item_kind::scoring:
    case item_kind::end_mission:
      return true;
    case item_kind::leg:         return find_leg_cai(m, item.leg) != nullptr;
    case item_kind::task:
    {
      const auto* l = find_leg_cai(m, item.leg);
      if (l != nullptr)
        for (const auto& t : l->tasks)
          if (t.id == item.id)
            return true;
      return false;
    }
    case item_kind::marker:
    {
      const auto* l = find_leg_cai(m, item.leg);
      return l != nullptr && item.index < l->markers.size();
    }
    case item_kind::instance:
    {
      // A mission-level instance has no leg; a leg instance is looked up in its leg.
      const std::vector<mx::mission::instance>* list = &m.instances;
      if (!item.leg.empty())
      {
        const auto* l = find_leg_cai(m, item.leg);
        if (l == nullptr)
          return false;
        list = &l->instances;
      }
      for (const auto& in : *list)
        if (in.id == item.id)
          return true;
      return false;
    }
    case item_kind::trigger:
      for (const auto& t : m.triggers)
        if (t.id == item.id)
          return true;
      return false;
    case item_kind::message:
      for (const auto& msg : m.messages)
        if (msg.id == item.id)
          return true;
      return false;
    case item_kind::object:
      for (const auto& o : m.objects)
        if (o.id == item.id)
          return true;
      return false;
  }
  return false;
}

// The worst severity for an item. See item_ref.hpp.
std::optional<severity> item_severity_cai(const mx::mission::mission& m, const load_report& report, const item_ref& item, bool include_children)
{
  std::optional<severity> worst;
  for (const auto& r : report.results)
  {
    const item_ref owner = item_for_path_cai(m, r.path);
    if (owner == item || (include_children && is_child_of_cai(owner, item)))
      worst = worse_cai(worst, r.level);
  }
  return worst;
}

// The results that belong to the item. See item_ref.hpp.
std::vector<check_result> item_results_cai(const mx::mission::mission& m, const load_report& report, const item_ref& item)
{
  std::vector<check_result> out;
  for (const auto& r : report.results)
    if (item_for_path_cai(m, r.path) == item)
      out.push_back(r);
  return out;
}

} // namespace mx::designer
