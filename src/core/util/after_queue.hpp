#pragma once
// =====================================================================================
// core/util/after_queue.hpp
// Developer: Snagar.Dev
//
// Role: build 112: things to do a little later, on the main thread, in the logic loop (v3's
//       "next flight loop" list): after some ticks, after some seconds, or once a condition is
//       true (with a time to give up). The loop calls run_cai() once per tick.
//
//   after_ticks_cai() - runs on the N-th tick from now (1 = the next tick).
//   after_sec_cai()   - runs on the first tick at or after now + seconds.
//   when_cai()        - runs on the first tick the condition is true; gives up after "give_up_sec"
//                       (then "on_give_up" runs, when there is one).
//   run_cai()         - one tick: runs what is due (an action may add more: they wait a tick).
//   empty_cai(), size_cai(), clear_cai().
//
// Main thread only (no lock): workers use main_queue_cai.
// =====================================================================================

#include <functional>
#include <string>
#include <vector>

namespace mx::util
{

class after_queue_cai
{
public:
  using action_fn    = std::function<void()>;
  using condition_fn = std::function<bool()>;

  void after_ticks_cai(std::string name, int ticks, action_fn action)
  {
    item next;
    next.name       = std::move(name);
    next.ticks_left = ticks < 1 ? 1 : ticks;
    next.action     = std::move(action);
    m_items.push_back(std::move(next));
  }

  void after_sec_cai(std::string name, double now_sec, double seconds, action_fn action)
  {
    item next;
    next.name   = std::move(name);
    next.at_sec = now_sec + (seconds < 0.0 ? 0.0 : seconds);
    next.action = std::move(action);
    m_items.push_back(std::move(next));
  }

  void when_cai(std::string name, double now_sec, condition_fn condition, action_fn action, double give_up_sec, action_fn on_give_up = {})
  {
    item next;
    next.name        = std::move(name);
    next.condition   = std::move(condition);
    next.action      = std::move(action);
    next.give_up_at  = now_sec + give_up_sec;
    next.on_give_up  = std::move(on_give_up);
    m_items.push_back(std::move(next));
  }

  // One tick: runs what is due; returns how many ran (given-up ones count too).
  int run_cai(double now_sec)
  {
    std::vector<item> waiting;
    waiting.swap(m_items);   // an action may add items: they go to m_items and wait a tick
    int ran = 0;
    for (auto& it : waiting)
    {
      bool due = false;
      bool gave_up = false;
      if (it.condition)
      {
        due = it.condition();
        gave_up = !due && now_sec >= it.give_up_at;
      }
      else if (it.ticks_left > 0)
        due = --it.ticks_left == 0;
      else
        due = now_sec >= it.at_sec;
      if (due)
      {
        if (it.action)
          it.action();
        ++ran;
      }
      else if (gave_up)
      {
        if (it.on_give_up)
          it.on_give_up();
        ++ran;
      }
      else
        m_items.push_back(std::move(it));
    }
    return ran;
  }

  [[nodiscard]] bool        empty_cai() const { return m_items.empty(); }
  [[nodiscard]] std::size_t size_cai() const { return m_items.size(); }
  void                      clear_cai() { m_items.clear(); }

private:
  struct item
  {
    std::string  name;
    int          ticks_left{ 0 };
    double       at_sec{ 0.0 };
    condition_fn condition;
    double       give_up_at{ 0.0 };
    action_fn    action;
    action_fn    on_give_up;
  };
  std::vector<item> m_items;
};

} // namespace mx::util
