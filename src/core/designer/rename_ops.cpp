// =====================================================================================
// core/designer/rename_ops.cpp
// Developer: Snagar.Dev
//
// Role:
//   Renames ids and their references (see rename_ops.hpp).
// =====================================================================================

#include "core/designer/rename_ops.hpp"

#include <algorithm>
#include <variant>

namespace mx::designer::ops
{
namespace
{

namespace mm = mx::mission;

// The center_refs of one area.
void visit_area_cai(mm::area& a, const std::function<void(mm::center_ref&)>& lmbda_visit)
{
  if (auto* c = std::get_if<mm::area_circle>(&a.shape); c != nullptr && c->center)
    lmbda_visit(*c->center);
}

// The center_refs of one marker.
void visit_marker_cai(mm::marker& mk, const std::function<void(mm::center_ref&)>& lmbda_visit)
{
  if (auto* s = std::get_if<mm::marker_single>(&mk.kind))
    lmbda_visit(s->at);
  else if (auto* r = std::get_if<mm::marker_ring>(&mk.kind); r != nullptr && r->center)
    lmbda_visit(*r->center);
}

// Renames task ids inside a success rule.
void rename_in_success_cai(mm::success_expr& e, const std::string& old_id, const std::string& new_id)
{
  if (e.op == mm::success_expr::op_type::task && e.task_id == old_id)
    e.task_id = new_id;
  for (auto& c : e.children)
    rename_in_success_cai(c, old_id, new_id);
}

// true when "id" is free and valid and "old_id" differs.
bool can_rename_cai(const std::string& old_id, const std::string& new_id, bool new_is_used)
{
  return old_id != new_id && is_valid_id_cai(new_id) && !new_is_used;
}

template <class List>
bool has_id_cai(const List& list, const std::string& id)
{
  return std::any_of(list.begin(), list.end(), [&](const auto& x) { return x.id == id; });
}

} // namespace

bool is_valid_id_cai(const std::string& id)
{
  if (id.empty())
    return false;
  return std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

void for_each_center_ref_cai(mm::mission& m, const std::function<void(mm::center_ref&)>& lmbda_visit)
{
  for (auto& l : m.flight_plan.legs)
  {
    for (auto& t : l.tasks)
      if (auto* loc = std::get_if<mm::task_location>(&t.kind))
        visit_area_cai(loc->where, lmbda_visit);
    for (auto& mk : l.markers)
      visit_marker_cai(mk, lmbda_visit);
    for (auto& in : l.instances)
      lmbda_visit(in.at);
  }
  for (auto& tr : m.triggers)
    visit_area_cai(tr.when.where, lmbda_visit);
  for (auto& in : m.instances)
    lmbda_visit(in.at);
}

void for_each_action_cai(mm::mission& m, const std::function<void(mm::action&)>& lmbda_visit)
{
  auto lmbda_list = [&](mm::action_list& list) {
    for (auto& a : list)
      lmbda_visit(a);
  };
  for (auto& l : m.flight_plan.legs)
  {
    lmbda_list(l.on_start);
    lmbda_list(l.on_success);
    lmbda_list(l.on_fail);
  }
  for (auto& tr : m.triggers)
    lmbda_list(tr.actions);
  for (auto& msg : m.messages)
    lmbda_list(msg.on_end);
}

bool rename_leg_cai(mm::mission& m, const std::string& old_id, const std::string& new_id)
{
  auto& legs = m.flight_plan.legs;
  auto  it   = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& l) { return l.id == old_id; });
  if (it == legs.end() || !can_rename_cai(old_id, new_id, has_id_cai(legs, new_id)))
    return false;
  it->id = new_id;

  for_each_center_ref_cai(m, [&](mm::center_ref& c) {
    if (c.leg_target && *c.leg_target == old_id)
      c.leg_target = new_id;
    if (c.task && c.task->leg == old_id)
      c.task->leg = new_id;
  });
  for_each_action_cai(m, [&](mm::action& a) {
    if (auto* s = std::get_if<mm::action_start_leg>(&a.kind); s != nullptr && s->leg == old_id)
      s->leg = new_id;
    if (auto* r = std::get_if<mm::action_reveal_leg>(&a.kind); r != nullptr && r->leg == old_id)
      r->leg = new_id;
  });
  for (auto& tr : m.triggers)
    std::replace(tr.active_in_legs.begin(), tr.active_in_legs.end(), old_id, new_id);
  return true;
}

bool rename_task_cai(mm::mission& m, const std::string& leg_id, const std::string& old_id, const std::string& new_id)
{
  auto& legs = m.flight_plan.legs;
  auto  l    = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& x) { return x.id == leg_id; });
  if (l == legs.end())
    return false;
  auto t = std::find_if(l->tasks.begin(), l->tasks.end(), [&](const mm::task& x) { return x.id == old_id; });
  if (t == l->tasks.end() || !can_rename_cai(old_id, new_id, has_id_cai(l->tasks, new_id)))
    return false;
  t->id = new_id;
  if (l->target.task == old_id)
    l->target.task = new_id;

  for (auto& other : l->tasks)
    std::replace(other.depends_on.begin(), other.depends_on.end(), old_id, new_id);
  if (l->success)
    rename_in_success_cai(*l->success, old_id, new_id);
  for_each_center_ref_cai(m, [&](mm::center_ref& c) {
    if (c.task && c.task->leg == leg_id && c.task->task == old_id)
      c.task->task = new_id;
  });
  return true;
}

bool rename_trigger_cai(mm::mission& m, const std::string& old_id, const std::string& new_id)
{
  auto it = std::find_if(m.triggers.begin(), m.triggers.end(), [&](const mm::trigger& x) { return x.id == old_id; });
  if (it == m.triggers.end() || !can_rename_cai(old_id, new_id, has_id_cai(m.triggers, new_id)))
    return false;
  it->id = new_id;
  for_each_center_ref_cai(m, [&](mm::center_ref& c) {
    if (c.trigger && *c.trigger == old_id)
      c.trigger = new_id;
  });
  return true;
}

bool rename_message_cai(mm::mission& m, const std::string& old_id, const std::string& new_id)
{
  auto it = std::find_if(m.messages.begin(), m.messages.end(), [&](const mm::message& x) { return x.id == old_id; });
  if (it == m.messages.end() || !can_rename_cai(old_id, new_id, has_id_cai(m.messages, new_id)))
    return false;
  it->id = new_id;
  for_each_action_cai(m, [&](mm::action& a) {
    if (auto* p = std::get_if<mm::action_play_message>(&a.kind); p != nullptr && p->message == old_id)
      p->message = new_id;
  });
  return true;
}

bool rename_object_cai(mm::mission& m, const std::string& old_id, const std::string& new_id)
{
  auto it = std::find_if(m.objects.begin(), m.objects.end(), [&](const mm::object_file& x) { return x.id == old_id; });
  if (it == m.objects.end() || !can_rename_cai(old_id, new_id, has_id_cai(m.objects, new_id)))
    return false;
  it->id = new_id;

  auto lmbda_inst = [&](std::vector<mm::instance>& list) {
    for (auto& in : list)
      if (in.object == old_id)
        in.object = new_id;
  };
  lmbda_inst(m.instances);
  for (auto& l : m.flight_plan.legs)
  {
    lmbda_inst(l.instances);
    for (auto& mk : l.markers)
      std::visit([&](auto& k) {
        if (k.object == old_id)
          k.object = new_id;
      }, mk.kind);
  }
  return true;
}

bool rename_instance_cai(mm::mission& m, const std::string& leg_id, const std::string& old_id, const std::string& new_id)
{
  std::vector<mm::instance>* list = &m.instances;
  if (!leg_id.empty())
  {
    auto& legs = m.flight_plan.legs;
    auto  l    = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& x) { return x.id == leg_id; });
    if (l == legs.end())
      return false;
    list = &l->instances;
  }
  auto it = std::find_if(list->begin(), list->end(), [&](const mm::instance& x) { return x.id == old_id; });
  if (it == list->end() || !can_rename_cai(old_id, new_id, has_id_cai(*list, new_id)))
    return false;
  it->id = new_id;
  return true;
}

bool rename_variable_cai(mm::mission& m, const std::string& old_id, const std::string& new_id)
{
  auto it = std::find_if(m.variables.begin(), m.variables.end(), [&](const mm::variable& x) { return x.id == old_id; });
  if (it == m.variables.end() || !can_rename_cai(old_id, new_id, has_id_cai(m.variables, new_id)))
    return false;
  it->id = new_id;
  for_each_action_cai(m, [&](mm::action& a) {
    if (auto* s = std::get_if<mm::action_set_variable>(&a.kind); s != nullptr && s->name == old_id)
      s->name = new_id;
  });
  return true;
}

} // namespace mx::designer::ops
