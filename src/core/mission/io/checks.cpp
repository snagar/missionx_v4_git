// =====================================================================================
// core/mission/io/checks.cpp
// Developer: Snagar.Dev
//
// Role:
//   Mission checks 3-7 (see checks.hpp).
//
// Flow inside this file:
//   run_checks_cai()
//     -> checker_cai::build_index_cai()   lists of ids and of all actions
//     -> check_ids_cai()                  step 3
//     -> check_links_cai()                step 4
//     -> check_tasks_cai()                step 5
//     -> check_flow_cai()                 step 6
//     -> check_files_cai()                step 7 (only with folders)
//     -> check_unused_cai()               warnings for things never used
// =====================================================================================

#include "core/mission/io/checks.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/mission/defaults.hpp"

namespace mx::mission::io
{
namespace
{

// Where an action lives.
enum class action_owner { leg_start, leg_success, leg_fail, trigger, message };

// action_ref
// Role: one action and where it is, so checks can loop over all actions at once.
struct action_ref
{
  const action* act{ nullptr };
  std::string   path;
  action_owner  owner{ action_owner::leg_start };
  int           leg_index{ -1 };   // owning leg, or -1
};

// Path of a leg.
std::string leg_path_cai(std::size_t i)
{
  return "/flight_plan/legs/" + std::to_string(i);
}

// checker_cai
// Role: runs all checks on one mission and writes results into one report.
// Functions:
//   run_cai()          - runs every step in order.
//   build_index_cai()  - id lists and the list of all actions.
//   check_ids_cai()    - step 3.
//   check_links_cai()  - step 4.
//   check_tasks_cai()  - step 5.
//   check_flow_cai()   - step 6.
//   check_files_cai()  - step 7.
//   check_unused_cai() - warnings for messages / objects / legs never used.
// Flow:
//   run_checks_cai() -> checker_cai(...).run_cai()
class checker_cai
{
public:
  // Keeps references to the mission, options and report for the run.
  checker_cai(const mission& m, const check_options& options, load_report& report)
    : m_mission(m), m_options(options), m_report(report)
  {
  }

  // Runs every step in order.
  void run_cai()
  {
    build_index_cai();
    check_ids_cai();
    check_links_cai();
    check_tasks_cai();
    check_flow_cai();
    if (m_options.folders)
      check_files_cai();
    check_unused_cai();
    check_missing_info_cai();
  }

private:
  // ---------------------------------------------------------------------------------
  // Index
  // ---------------------------------------------------------------------------------

  // Builds the id lists and the list of all actions.
  void build_index_cai()
  {
    const auto& legs = m_mission.flight_plan.legs;
    for (std::size_t i = 0; i < legs.size(); ++i)
      m_leg_index.emplace(legs[i].id, i);   // first one wins; duplicates are reported in step 3

    for (const auto& msg : m_mission.messages)
      m_message_ids.insert(msg.id);
    for (const auto& obj : m_mission.objects)
      m_object_ids.insert(obj.id);
    for (const auto& v : m_mission.variables)
      m_variable_ids.insert(v.id);

    // step 1: actions in legs
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
      add_actions_cai(legs[i].on_start, leg_path_cai(i) + "/on_start", action_owner::leg_start, static_cast<int>(i));
      add_actions_cai(legs[i].on_success, leg_path_cai(i) + "/on_success", action_owner::leg_success, static_cast<int>(i));
      add_actions_cai(legs[i].on_fail, leg_path_cai(i) + "/on_fail", action_owner::leg_fail, static_cast<int>(i));
    }

    // step 2: actions in triggers and messages
    for (std::size_t i = 0; i < m_mission.triggers.size(); ++i)
      add_actions_cai(m_mission.triggers[i].actions, "/triggers/" + std::to_string(i) + "/actions", action_owner::trigger, -1);
    for (const auto& msg : m_mission.messages)
      add_actions_cai(msg.on_end, "/messages/" + msg.id + "/on_end", action_owner::message, -1);
  }

  // Adds one action list to the list of all actions.
  void add_actions_cai(const action_list& list, const std::string& path, action_owner owner, int leg_index)
  {
    for (std::size_t i = 0; i < list.size(); ++i)
      m_actions.push_back({ &list[i], path + "/" + std::to_string(i), owner, leg_index });
    m_action_lists.push_back({ &list, path });
  }

  // "go to leg" (start_leg) and "end mission" change the flow: at most one per list, and last.
  void check_flow_actions_cai(const action_list& list, const std::string& path)
  {
    int         flow  = 0;
    std::size_t first = list.size();
    for (std::size_t i = 0; i < list.size(); ++i)
      if (std::holds_alternative<action_start_leg>(list[i].kind) || std::holds_alternative<action_end_mission>(list[i].kind))
      {
        ++flow;
        first = std::min(first, i);
      }
    if (flow > 1)
      m_report.add_error(path, "only one \"go to leg\" or \"end mission\" per action list (it ends the list)");
    else if (flow == 1 && first != list.size() - 1)
      m_report.add_error(path + "/" + std::to_string(first), "\"go to leg\" and \"end mission\" must be the last action of the list");
  }

  // ---------------------------------------------------------------------------------
  // Step 3: ids
  // ---------------------------------------------------------------------------------

  // Checks that ids are unique per kind.
  void check_ids_cai()
  {
    const auto& legs = m_mission.flight_plan.legs;

    // step 1: legs
    std::set<std::string> seen_legs;
    for (std::size_t i = 0; i < legs.size(); ++i)
      if (!seen_legs.insert(legs[i].id).second)
        m_report.add_error(leg_path_cai(i) + "/id", "duplicate leg id '" + legs[i].id + "'");

    // step 2: tasks, unique inside their leg
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
      std::set<std::string> seen_tasks;
      for (std::size_t k = 0; k < legs[i].tasks.size(); ++k)
        if (!seen_tasks.insert(legs[i].tasks[k].id).second)
          m_report.add_error(leg_path_cai(i) + "/tasks/" + std::to_string(k) + "/id",
                             "duplicate task id '" + legs[i].tasks[k].id + "' in this leg");
    }

    // step 3: triggers
    std::set<std::string> seen_triggers;
    for (std::size_t i = 0; i < m_mission.triggers.size(); ++i)
      if (!seen_triggers.insert(m_mission.triggers[i].id).second)
        m_report.add_error("/triggers/" + std::to_string(i) + "/id", "duplicate trigger id '" + m_mission.triggers[i].id + "'");

    // step 4: instances, unique in the whole mission (mission level and all legs)
    std::set<std::string> seen_instances;
    auto lmbda_check_instance = [&](const instance& in, const std::string& path) {
      if (!seen_instances.insert(in.id).second)
        m_report.add_error(path + "/id", "duplicate instance id '" + in.id + "'");
      check_show_distance_cai(in.show_distance_m, path + "/show_distance_m");
    };
    for (std::size_t i = 0; i < m_mission.objects.size(); ++i)
      check_show_distance_cai(m_mission.objects[i].show_distance_m, "/objects/" + m_mission.objects[i].id + "/show_distance_m");
    for (std::size_t i = 0; i < m_mission.instances.size(); ++i)
      lmbda_check_instance(m_mission.instances[i], "/instances/" + std::to_string(i));
    for (std::size_t i = 0; i < legs.size(); ++i)
      for (std::size_t k = 0; k < legs[i].instances.size(); ++k)
        lmbda_check_instance(legs[i].instances[k], leg_path_cai(i) + "/instances/" + std::to_string(k));
  }

  // ---------------------------------------------------------------------------------
  // Info: what is not filled in yet (FIXES D33). Never blocks, never a warning.
  // ---------------------------------------------------------------------------------

  void check_missing_info_cai()
  {
    auto lmbda_empty_text = [](const text_block& t) {
      if (t.how == text_block::form::file)
        return t.file.empty();
      for (const auto& line : t.lines)
        if (!line.empty())
          return false;
      return true;
    };

    if (m_mission.info.title.empty())
      m_report.add_info("/mission/title", "the mission has no title yet");
    if (m_mission.start.lat == 0.0 && m_mission.start.lon == 0.0)
      m_report.add_info("/start", "the start has no position yet (capture the plane)");
    if (!m_mission.briefer || lmbda_empty_text(m_mission.briefer->text))
      m_report.add_info("/briefer", "the briefer has no text yet");
    for (const auto& msg : m_mission.messages)
      if (lmbda_empty_text(msg.text))
        m_report.add_info("/messages/" + msg.id + "/text", "message '" + msg.id + "' has no text yet");
    const auto& legs = m_mission.flight_plan.legs;
    for (std::size_t i = 0; i < legs.size(); ++i)
      if (!legs[i].target.has_task())
        m_report.add_info(leg_path_cai(i) + "/target", "leg '" + legs[i].id + "' has no target task: no GPS waypoint, no map position");
  }

  // ---------------------------------------------------------------------------------
  // Step 4: links
  // ---------------------------------------------------------------------------------

  // Checks that a leg id exists.
  bool check_leg_ref_cai(const std::string& id, const std::string& path)
  {
    if (m_leg_index.count(id) != 0)
      return true;
    m_report.add_error(path, "unknown leg '" + id + "'");
    return false;
  }

  // Checks the references of a position (leg target, task, trigger, plane).
  // "plane_allowed" is true only for "at" of instances and markers.
  void check_center_cai(const center_ref& c, const std::string& path, bool plane_allowed = false)
  {
    if (c.plane && !plane_allowed)
      m_report.add_error(path + "/plane", "the plane's position can only be used in \"at\" of instances and markers");
    if (c.plane && plane_allowed && !c.offset)
      m_report.add_warning(path, "plane position without an offset: the object will be placed inside the plane");

    if (c.leg_target && check_leg_ref_cai(*c.leg_target, path + "/leg_target")
        && !m_mission.flight_plan.legs[m_leg_index.at(*c.leg_target)].target.has_task())
      m_report.add_error(path + "/leg_target", "leg '" + *c.leg_target + "' has no target task, so it has no position");

    if (c.task && check_leg_ref_cai(c.task->leg, path + "/leg"))
    {
      const auto& l     = m_mission.flight_plan.legs[m_leg_index.at(c.task->leg)];
      bool        found = false;
      for (const auto& t : l.tasks)
        found = found || t.id == c.task->task;
      if (!found)
        m_report.add_error(path + "/task", "unknown task '" + c.task->task + "' in leg '" + c.task->leg + "'");
    }

    if (c.trigger)
    {
      bool found = false;
      for (const auto& t : m_mission.triggers)
        found = found || t.id == *c.trigger;
      if (!found)
        m_report.add_error(path + "/trigger", "unknown trigger '" + *c.trigger + "'");
    }
  }

  // "show within": 100 m .. 50 nm (FIXES E1).
  void check_show_distance_cai(const std::optional<double>& v, const std::string& path)
  {
    if (v && (*v < k_show_distance_min_m || *v > k_show_distance_max_m))
      m_report.add_error(path, "\"show within\" must be from 100 m to 50 nm (92600 m)");
  }

  // Checks the references of an optional position.
  void check_center_cai(const std::optional<center_ref>& c, const std::string& path)
  {
    if (c)
      check_center_cai(*c, path);
  }

  // Checks the center of an area (circles only).
  void check_area_links_cai(const area& a, const std::string& path, const std::optional<bool>& on_ground = std::nullopt)
  {
    // on the ground: there is no height to check (FIXES D59)
    if (on_ground.value_or(false) && (a.agl_ft || a.elev_ft))
      m_report.add_error(path, "on the ground and a height band cannot both be set: remove the height band");
    // one height band only (FIXES D55)
    if (a.agl_ft && a.elev_ft)
      m_report.add_error(path, "use one height band (above ground or above sea level), not both");
    if (const auto* circle = std::get_if<area_circle>(&a.shape))
      check_center_cai(circle->center, path + "/center");
  }

  // Checks that an object id exists, and marks it used.
  void check_object_ref_cai(const std::string& id, const std::string& path)
  {
    if (m_object_ids.count(id) == 0)
      m_report.add_error(path, "unknown 3D object '" + id + "' (add it to \"objects\")");
    else
      m_used_objects.insert(id);
  }

  // Checks every link in the mission.
  void check_links_cai()
  {
    const auto& legs = m_mission.flight_plan.legs;

    for (std::size_t i = 0; i < legs.size(); ++i)
    {
      const auto&       l  = legs[i];
      const std::string lp = leg_path_cai(i);

      // step 1: task ids of this leg
      std::set<std::string> task_ids;
      for (const auto& t : l.tasks)
        task_ids.insert(t.id);

      // step 2: depends_on and areas
      for (std::size_t k = 0; k < l.tasks.size(); ++k)
      {
        const auto&       t  = l.tasks[k];
        const std::string tp = lp + "/tasks/" + std::to_string(k);
        for (std::size_t d = 0; d < t.depends_on.size(); ++d)
        {
          const std::string dp = tp + "/depends_on/" + std::to_string(d);
          if (t.depends_on[d] == t.id)
            m_report.add_error(dp, "task '" + t.id + "' depends on itself");
          else if (task_ids.count(t.depends_on[d]) == 0)
            m_report.add_error(dp, "unknown task '" + t.depends_on[d] + "' in this leg");
        }
        if (const auto* loc = std::get_if<task_location>(&t.kind))
        {
          check_area_links_cai(loc->where, tp + "/area", loc->on_ground);
          // a task's area needs its own center: the leg's target comes from a task (FIXES D30)
          if (const auto* circle = std::get_if<area_circle>(&loc->where.shape); circle != nullptr && !circle->center)
            m_report.add_error(tp + "/area", "a task's area needs its own center (a point, a leg's target, a task's area or a trigger's area)");
          else if (circle != nullptr && circle->center->leg_target && *circle->center->leg_target == l.id && l.target.task == t.id)
            m_report.add_error(tp + "/area/center", "this task is the leg's target, so its center cannot be the leg's target (a loop)");
        }
      }

      // step 3: success groups
      if (l.success)
        check_success_links_cai(*l.success, task_ids, lp + "/success");

      // step 4: markers and instances
      for (std::size_t k = 0; k < l.markers.size(); ++k)
      {
        const std::string mp = lp + "/markers/" + std::to_string(k);
        if (const auto* s = std::get_if<marker_single>(&l.markers[k].kind))
        {
          check_object_ref_cai(s->object, mp + "/object");
          check_center_cai(s->at, mp + "/at", true);
        }
        else if (const auto* r = std::get_if<marker_ring>(&l.markers[k].kind))
        {
          check_object_ref_cai(r->object, mp + "/object");
          check_center_cai(r->center, mp + "/center");
        }
      }
      for (std::size_t k = 0; k < l.instances.size(); ++k)
      {
        const std::string ip = lp + "/instances/" + std::to_string(k);
        check_object_ref_cai(l.instances[k].object, ip + "/object");
        check_center_cai(l.instances[k].at, ip + "/at", true);
      }

      // step 4b: the leg target is one of its tasks; without one, nothing may use "own target"
      bool has_target = false;
      if (l.target.has_task())
      {
        for (const auto& t : l.tasks)
          has_target = has_target || t.id == l.target.task;
        if (!has_target)
          m_report.add_error(lp + "/target/task", "unknown task '" + l.target.task + "' in this leg");
      }
      const std::string no_target = "this leg has no target task, so \"own target\" has no position (pick a target task)";
      for (std::size_t k = 0; k < l.markers.size() && !has_target; ++k)
      {
        const auto& kind = l.markers[k].kind;
        const auto* s    = std::get_if<marker_single>(&kind);
        const auto* r    = std::get_if<marker_ring>(&kind);
        if ((s != nullptr && s->at.is_own_target()) || (r != nullptr && !r->center))
          m_report.add_error(lp + "/markers/" + std::to_string(k), no_target);
      }
      for (std::size_t k = 0; k < l.instances.size() && !has_target; ++k)
        if (l.instances[k].at.is_own_target())
          m_report.add_error(lp + "/instances/" + std::to_string(k) + "/at", no_target);
      for (std::size_t k = 0; k < l.tasks.size(); ++k)
        if (const auto* lh = std::get_if<task_land_hover>(&l.tasks[k].kind))
        {
          const std::string tp = lp + "/tasks/" + std::to_string(k);
          if (lh->at.is_own_target())
            m_report.add_error(tp + "/at", "a land / hover task needs its own position (a point, a leg's target, a task's area or a trigger's area)");
          else
            check_center_cai(lh->at, tp + "/at");
        }
    }

    // step 5: mission-level instances ("target" only works inside a leg)
    for (std::size_t k = 0; k < m_mission.instances.size(); ++k)
    {
      const std::string ip = "/instances/" + std::to_string(k);
      check_object_ref_cai(m_mission.instances[k].object, ip + "/object");
      if (m_mission.instances[k].at.is_own_target())
        m_report.add_error(ip + "/at", "a mission-level instance needs a position: a point, {\"leg_target\"}, "
                                       "{\"leg\", \"task\"} or {\"trigger\"}; \"target\" only works inside a leg");
      else
        check_center_cai(m_mission.instances[k].at, ip + "/at", true);
    }

    // step 6: triggers
    for (std::size_t i = 0; i < m_mission.triggers.size(); ++i)
    {
      const auto&       t  = m_mission.triggers[i];
      const std::string tp = "/triggers/" + std::to_string(i);
      check_area_links_cai(t.when.where, tp + "/when/area", t.when.on_ground);
      if (t.actions.empty())
        m_report.add_warning(tp, "trigger '" + t.id + "' has no actions, so it does nothing");
      for (std::size_t k = 0; k < t.active_in_legs.size(); ++k)
        check_leg_ref_cai(t.active_in_legs[k], tp + "/active_in_legs/" + std::to_string(k));
    }

    // step 7: every action, and the flow rule of every list
    for (const auto& ref : m_actions)
      check_action_links_cai(ref);
    for (const auto& [list, path] : m_action_lists)
      check_flow_actions_cai(*list, path);
  }

  // Checks the task ids used in a success rule.
  void check_success_links_cai(const success_expr& s, const std::set<std::string>& task_ids, const std::string& path)
  {
    if (s.op == success_expr::op_type::task)
    {
      if (task_ids.count(s.task_id) == 0)
        m_report.add_error(path, "unknown task '" + s.task_id + "' in this leg");
      return;
    }

    const std::string group = s.op == success_expr::op_type::all_of   ? "/all_of"
                              : s.op == success_expr::op_type::any_of ? "/any_of"
                                                                      : "/not";
    for (std::size_t i = 0; i < s.children.size(); ++i)
      check_success_links_cai(s.children[i], task_ids,
                              s.op == success_expr::op_type::not_op ? path + group : path + group + "/" + std::to_string(i));
  }

  // Checks the links of one action.
  void check_action_links_cai(const action_ref& ref)
  {
    const auto& kind = ref.act->kind;
    if (const auto* pm = std::get_if<action_play_message>(&kind))
    {
      if (m_message_ids.count(pm->message) == 0)
        m_report.add_error(ref.path + "/message", "unknown message '" + pm->message + "'");
      else
        m_used_messages.insert(pm->message);
    }
    else if (const auto* sl = std::get_if<action_start_leg>(&kind))
    {
      check_leg_ref_cai(sl->leg, ref.path + "/leg");
    }
    else if (const auto* rl = std::get_if<action_reveal_leg>(&kind))
    {
      check_leg_ref_cai(rl->leg, ref.path + "/leg");
    }
    else if (const auto* sv = std::get_if<action_set_variable>(&kind))
    {
      if (m_variable_ids.count(sv->name) == 0)
        m_report.add_warning(ref.path + "/name", "variable '" + sv->name + "' is not declared in \"variables\"");
    }
  }

  // ---------------------------------------------------------------------------------
  // Step 5: tasks
  // ---------------------------------------------------------------------------------

  // Checks low <= high.
  void check_range_cai(const std::optional<value_range>& r, const std::string& path)
  {
    if (r && r->low > r->high)
      m_report.add_error(path, "\"min\" is larger than \"max\"");
  }

  // Checks an area's own rules.
  void check_area_rules_cai(const area& a, const std::string& path)
  {
    if (const auto* c = std::get_if<area_circle>(&a.shape))
    {
      if (c->radius_m.has_value() == c->radius_nm.has_value())
        m_report.add_error(path, "a circle needs exactly one of \"radius_m\" or \"radius_nm\"");
    }
    check_range_cai(a.agl_ft, path + "/agl_ft");
    check_range_cai(a.elev_ft, path + "/elev_ft");
  }

  // Collects the task ids used in a success rule.
  static void collect_success_ids_cai(const success_expr& s, std::set<std::string>& out)
  {
    if (s.op == success_expr::op_type::task)
      out.insert(s.task_id);
    for (const auto& c : s.children)
      collect_success_ids_cai(c, out);
  }

  // Checks task rules, depends_on loops and task use for every leg.
  void check_tasks_cai()
  {
    const auto& legs = m_mission.flight_plan.legs;

    for (std::size_t i = 0; i < legs.size(); ++i)
    {
      const auto&       l  = legs[i];
      const std::string lp = leg_path_cai(i);

      // step 1: rules per task type
      for (std::size_t k = 0; k < l.tasks.size(); ++k)
      {
        const auto&       t  = l.tasks[k];
        const std::string tp = lp + "/tasks/" + std::to_string(k);

        if (const auto* loc = std::get_if<task_location>(&t.kind))
          check_area_rules_cai(loc->where, tp + "/area");
        else if (const auto* lh = std::get_if<task_land_hover>(&t.kind))
        {
          const double hover_m = lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : k_default_hover_radius_m;
          const double land_m  = lh->land && lh->land->radius_m ? *lh->land->radius_m : k_default_land_radius_m;
          if (hover_allowed_cai(*lh) && hover_m >= land_m)   // 102 fix7: landing only: no hover area
            m_report.add_error(tp, "hover radius (" + std::to_string(static_cast<int>(hover_m)) +
                                     " m) must be smaller than the landing radius (" +
                                     std::to_string(static_cast<int>(land_m)) + " m)");
          if (lh->hover)
            check_range_cai(lh->hover->agl_ft, tp + "/hover/agl_ft");
          // build 93: the scene shows "marker" over a land / hover target and "ring_marker" for
          // its rings without the task naming them: they are used
          if (m_object_ids.count(k_default_marker_object) != 0)
            m_used_objects.insert(k_default_marker_object);
          if (lh->rings.value_or(true) && m_object_ids.count(k_default_ring_object) != 0)
            m_used_objects.insert(k_default_ring_object);
        }
      }

      // step 2: depends_on loops
      check_depends_loops_cai(l, lp);

      // step 3: can the leg succeed, and is every task used?
      std::set<std::string> used;
      if (l.success)
        collect_success_ids_cai(*l.success, used);
      for (const auto& t : l.tasks)
        for (const auto& d : t.depends_on)
          used.insert(d);

      std::vector<std::string> mandatory_ids;
      for (std::size_t k = 0; k < l.tasks.size(); ++k)
      {
        const auto& t         = l.tasks[k];
        const bool  mandatory = t.mandatory.value_or(k_default_task_mandatory);
        if (mandatory)
          mandatory_ids.push_back(t.id);

        const bool counts = l.success ? used.count(t.id) != 0 : (mandatory || used.count(t.id) != 0);
        // build 49 (N3): a waypoint (not mandatory, a location task at any height) is on purpose:
        // it is shown on the map and flown past, it never decides the leg
        const auto* loc         = std::get_if<task_location>(&t.kind);
        const bool  is_waypoint = !mandatory && loc != nullptr && !loc->on_ground.value_or(false);
        if (!counts && !is_waypoint)
          m_report.add_warning(lp + "/tasks/" + std::to_string(k),
                               "task '" + t.id + "' has no effect: it is not in the success rule and no task depends on it");
      }
      // build 99: the deck shows a leg's title on one line
      if (l.title && l.title->size() > k_leg_title_warn_chars)
        m_report.add_warning(lp + "/title", "the title has " + std::to_string(l.title->size()) + " characters; the deck shows one line (about " +
                                              std::to_string(k_leg_title_warn_chars) + "), the rest is cut. Put longer text in the leg's \"description\"");
      if (!l.success && mandatory_ids.empty() && !l.tasks.empty())
        m_report.add_warning(lp, "leg has no mandatory task and no \"success\" rule: it ends at once (its scripts / actions run, then the next leg starts)");   // build 47: was an error

      // step 4: more than one mandatory task (no success rule): all must succeed,
      //         so the designer should check they do not conflict
      if (!l.success && mandatory_ids.size() > 1)
      {
        std::string list;
        for (const auto& id : mandatory_ids)
          list += (list.empty() ? "" : ", ") + id;
        m_report.add_warning(lp, "leg '" + l.id + "' has " + std::to_string(mandatory_ids.size()) + " mandatory tasks (" + list +
                                   "): all must succeed; check that they do not conflict");
      }
    }

    // step 5: scoring bands
    if (m_mission.scoring)
    {
      auto lmbda_rule = [&](const std::optional<score_rule>& r, const std::string& path) {
        if (!r)
          return;
        auto lmbda_band = [&](const std::optional<score_band>& b, const std::string& bp) {
          if (b && b->low > b->high)
            m_report.add_error(bp, "\"min\" is larger than \"max\"");
        };
        lmbda_band(r->best, path + "/best");
        lmbda_band(r->good, path + "/good");
        lmbda_band(r->average, path + "/average");
      };
      lmbda_rule(m_mission.scoring->pitch_deg, "/scoring/pitch_deg");
      lmbda_rule(m_mission.scoring->roll_deg, "/scoring/roll_deg");
      lmbda_rule(m_mission.scoring->g_force, "/scoring/g_force");
      lmbda_rule(m_mission.scoring->center_line_m, "/scoring/center_line_m");
    }
  }

  // Finds depends_on loops inside one leg (a -> b -> a). Each loop is reported once.
  void check_depends_loops_cai(const leg& l, const std::string& lp)
  {
    std::map<std::string, std::size_t> index;
    for (std::size_t k = 0; k < l.tasks.size(); ++k)
      index.emplace(l.tasks[k].id, k);

    // 0 = not visited, 1 = on the current path, 2 = done
    std::vector<int> state(l.tasks.size(), 0);

    std::function<bool(std::size_t)> lmbda_visit = [&](std::size_t k) -> bool {
      state[k] = 1;
      for (const auto& d : l.tasks[k].depends_on)
      {
        auto it = index.find(d);
        if (it == index.end() || it->second == k)
          continue;  // unknown or self: reported in step 4
        if (state[it->second] == 1)
        {
          m_report.add_error(lp + "/tasks/" + std::to_string(k) + "/depends_on",
                             "depends_on loop: '" + l.tasks[k].id + "' and '" + d + "' wait for each other");
          return true;
        }
        if (state[it->second] == 0 && lmbda_visit(it->second))
          return true;
      }
      state[k] = 2;
      return false;
    };

    for (std::size_t k = 0; k < l.tasks.size(); ++k)
      if (state[k] == 0)
        lmbda_visit(k);
  }

  // ---------------------------------------------------------------------------------
  // Step 6: leg flow
  // ---------------------------------------------------------------------------------

  // Checks that every leg can be reached and that the mission can end.
  void check_flow_cai()
  {
    const auto& legs = m_mission.flight_plan.legs;
    if (legs.empty())
      return;  // the schema requires at least one leg

    std::vector<bool>     reached(legs.size(), false);
    std::set<std::string> revealed;
    bool                  can_end = false;

    // step 1: actions outside legs (triggers, messages) may start legs or end the mission
    std::vector<std::size_t> todo{ 0 };
    for (const auto& ref : m_actions)
    {
      if (ref.leg_index >= 0)
        continue;
      collect_flow_cai(*ref.act, todo, revealed, can_end);
    }

    // step 2: walk from the first leg
    while (!todo.empty())
    {
      const std::size_t i = todo.back();
      todo.pop_back();
      if (reached[i])
        continue;
      reached[i] = true;

      const auto& l = legs[i];
      for (const auto* list : { &l.on_start, &l.on_success, &l.on_fail })
        for (const auto& a : *list)
          collect_flow_cai(a, todo, revealed, can_end);

      // step 3: implicit next leg (or implicit end after the last leg)
      bool explicit_next = false;
      for (const auto& a : l.on_success)
        if (std::holds_alternative<action_start_leg>(a.kind) || std::holds_alternative<action_end_mission>(a.kind))
          explicit_next = true;
      if (!explicit_next)
      {
        if (i + 1 < legs.size())
          todo.push_back(i + 1);
        else
          can_end = true;
      }
    }

    // step 4: report
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
      if (reached[i])
        continue;
      if (revealed.count(legs[i].id) != 0)
        m_report.add_warning(leg_path_cai(i), "leg '" + legs[i].id + "' is revealed but never started");
      else
        m_report.add_warning(leg_path_cai(i), "leg '" + legs[i].id + "' can never be reached (nothing starts it)");
    }
    if (!can_end)
      m_report.add_error("/flight_plan", "the mission can never end: no reachable end_mission and no last leg that ends it");
  }

  // Adds the flow effect of one action.
  void collect_flow_cai(const action& a, std::vector<std::size_t>& todo, std::set<std::string>& revealed, bool& can_end)
  {
    if (const auto* sl = std::get_if<action_start_leg>(&a.kind))
    {
      auto it = m_leg_index.find(sl->leg);
      if (it != m_leg_index.end())
        todo.push_back(it->second);
    }
    else if (const auto* rl = std::get_if<action_reveal_leg>(&a.kind))
    {
      revealed.insert(rl->leg);
    }
    else if (std::holds_alternative<action_end_mission>(a.kind))
    {
      can_end = true;
    }
  }

  // ---------------------------------------------------------------------------------
  // Step 7: files
  // ---------------------------------------------------------------------------------

  // Looks up one file and warns when it is missing.
  void check_file_cai(file_kind kind, const std::string& path_text, const std::string& json_path, const std::string& missing_text)
  {
    const auto r = resolve_file_cai(*m_options.folders, kind, path_text, m_options.finder, json_path, m_report);
    if (r.how != found_as::not_found)
      return;
    if (kind == file_kind::script)
      m_report.add_error(json_path, "script file not found: " + path_text);
    else
      m_report.add_warning(json_path, missing_text + ": " + path_text);
  }

  // Checks a text block that lives in a file.
  void check_text_file_cai(const std::optional<text_block>& t, const std::string& json_path)
  {
    if (t && t->how == text_block::form::file)
      check_file_cai(file_kind::text, t->file, json_path + "/file", "text file not found");
  }

  // Checks every file the mission refers to.
  void check_files_cai()
  {
    // step 1: images
    if (m_mission.info.image)
      check_file_cai(file_kind::image, *m_mission.info.image, "/mission/image", "image not found");
    if (m_mission.end_mission)
    {
      if (m_mission.end_mission->success && m_mission.end_mission->success->image)
        check_file_cai(file_kind::image, *m_mission.end_mission->success->image, "/end_mission/success/image", "image not found");
      if (m_mission.end_mission->fail && m_mission.end_mission->fail->image)
        check_file_cai(file_kind::image, *m_mission.end_mission->fail->image, "/end_mission/fail/image", "image not found");
    }

    // step 2: texts in files
    if (m_mission.briefer)
      check_text_file_cai(m_mission.briefer->text, "/briefer/text");
    const auto& legs = m_mission.flight_plan.legs;
    for (std::size_t i = 0; i < legs.size(); ++i)
      check_text_file_cai(legs[i].description, leg_path_cai(i) + "/description");
    if (m_mission.end_mission)
    {
      if (m_mission.end_mission->success)
        check_text_file_cai(m_mission.end_mission->success->text, "/end_mission/success/text");
      if (m_mission.end_mission->fail)
        check_text_file_cai(m_mission.end_mission->fail->text, "/end_mission/fail/text");
    }

    // step 3: messages: text files and sounds
    for (const auto& msg : m_mission.messages)
    {
      const std::string mp = "/messages/" + msg.id;
      check_text_file_cai(msg.text, mp + "/text");
      if (msg.sound)
        check_file_cai(file_kind::sound, *msg.sound, mp + "/sound", "sound file not found, the message is shown without sound");
    }

    // step 4: 3D object files (library first, then physical)
    for (const auto& obj : m_mission.objects)
      check_file_cai(file_kind::object, obj.file, "/objects/" + obj.id + "/file",
                     "3D object file not found, its instances will not be placed");
  }

  // ---------------------------------------------------------------------------------
  // Unused things
  // ---------------------------------------------------------------------------------

  // Warns about messages and objects that are never used, and a missing briefer.
  void check_unused_cai()
  {
    for (const auto& msg : m_mission.messages)
      if (m_used_messages.count(msg.id) == 0)
        m_report.add_warning("/messages/" + msg.id, "message '" + msg.id + "' is never played");

    for (const auto& obj : m_mission.objects)
      if (m_used_objects.count(obj.id) == 0)
        m_report.add_warning("/objects/" + obj.id, "3D object '" + obj.id + "' is never used");

    bool has_briefer = false;
    if (m_mission.briefer)
      for (const auto& line : m_mission.briefer->text.lines)
        if (!line.empty())
          has_briefer = true;
    if (m_mission.briefer && m_mission.briefer->text.how == text_block::form::file)
      has_briefer = true;
    if (!has_briefer)
      m_report.add_warning("/briefer", "the mission has no briefer text");
  }

  const mission&       m_mission;
  const check_options& m_options;
  load_report&         m_report;

  std::map<std::string, std::size_t> m_leg_index;
  std::set<std::string>              m_message_ids;
  std::set<std::string>              m_object_ids;
  std::set<std::string>              m_variable_ids;
  std::set<std::string>              m_used_messages;
  std::set<std::string>              m_used_objects;
  std::vector<action_ref>            m_actions;
  std::vector<std::pair<const action_list*, std::string>> m_action_lists;   // every action list and its path
};

} // namespace


// Runs checks 3-7. See checks.hpp.
void run_checks_cai(const mission& m, const check_options& options, load_report& report)
{
  checker_cai(m, options, report).run_cai();
}

} // namespace mx::mission::io
