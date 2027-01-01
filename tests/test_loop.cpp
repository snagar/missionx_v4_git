// =====================================================================================
// tests/test_loop.cpp
// Developer: Snagar.Dev
//
// Role: build 112: the logic loop's gears and the "after" queue.
// =====================================================================================

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/util/after_queue.hpp"
#include "core/util/loop_gears.hpp"

TEST_CASE("loop gears: once a second; faster while held (112)")
{
  mx::util::loop_gears_cai gears;
  CHECK(gears.next_interval_cai(0.0) == doctest::Approx(1.0f));
  gears.hold_cai(mx::util::loop_gear::fast, 2.0);
  CHECK(gears.next_interval_cai(1.0) == doctest::Approx(0.5f));
  gears.hold_cai(mx::util::loop_gear::every_frame, 1.5);
  CHECK(gears.next_interval_cai(1.0) < 0.0f);                       // every frame wins
  CHECK(gears.gear_cai(1.7) == mx::util::loop_gear::fast);           // every frame ended
  gears.hold_cai(mx::util::loop_gear::fast, 1.0);                    // an earlier end does not shorten it
  CHECK(gears.gear_cai(1.9) == mx::util::loop_gear::fast);
  CHECK(gears.next_interval_cai(2.5) == doctest::Approx(1.0f));      // back to normal
}

TEST_CASE("after queue: ticks, seconds, a condition, giving up (112)")
{
  mx::util::after_queue_cai after;
  std::vector<std::string>  done;
  after.after_ticks_cai("two ticks", 2, [&] { done.push_back("ticks"); });
  after.after_sec_cai("one second", 0.0, 1.0, [&] { done.push_back("seconds"); });
  bool ready = false;
  after.when_cai("when ready", 0.0, [&] { return ready; }, [&] { done.push_back("ready"); }, 5.0);
  after.when_cai("never", 0.0, [] { return false; }, [&] { done.push_back("never"); }, 2.0, [&] { done.push_back("gave up"); });

  CHECK(after.run_cai(0.5) == 0);   // tick 1
  CHECK(done.empty());
  CHECK(after.run_cai(1.0) == 2);   // tick 2: the two ticks and the second
  CHECK(done == std::vector<std::string>{ "ticks", "seconds" });
  ready = true;
  after.run_cai(1.5);
  CHECK(done.back() == "ready");
  after.run_cai(2.5);               // "never" gives up
  CHECK(done.back() == "gave up");
  CHECK(after.empty_cai());

  // an action that adds an item: it waits for the next tick
  after.after_ticks_cai("first", 1, [&] { after.after_ticks_cai("second", 1, [&] { done.push_back("second"); }); });
  after.run_cai(3.0);
  CHECK(done.back() == "gave up");
  after.run_cai(3.5);
  CHECK(done.back() == "second");
}

#include "core/util/clocks.hpp"

TEST_CASE("settle gate: waits sim seconds after a load; gives up on the os clock (113)")
{
  mx::util::settle_gate_cai gate;
  CHECK_FALSE(gate.settling_cai(0.0, 0.0));       // nothing loaded: no wait
  gate.loaded_cai(100.0, 1000.0);
  CHECK(gate.settling_cai(102.0, 1002.0, 4.0));   // 2 sim seconds: still settling
  CHECK(gate.settling_cai(102.0, 1020.0, 4.0));   // paused: the sim clock stands, the os one runs
  CHECK_FALSE(gate.settling_cai(104.0, 1021.0, 4.0));   // 4 sim seconds: ready
  CHECK_FALSE(gate.settling_cai(104.5, 1022.0, 4.0));   // and stays ready
  gate.loaded_cai(200.0, 2000.0);
  CHECK(gate.settling_cai(200.0, 2029.0, 4.0));          // paused a long time...
  CHECK_FALSE(gate.settling_cai(200.0, 2030.0, 4.0));    // ...the give-up limit (30 s)
}
