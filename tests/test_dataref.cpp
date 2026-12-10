// =====================================================================================
// tests/test_dataref.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/sim/dataref (names, read / write by type, arrays and ranges, text,
//   read-only, registry, ramps) with the fake backend.
// =====================================================================================

#include <doctest/doctest.h>

#include <thread>

#include "core/sim/dataref.hpp"
#include "core/sim/fake/fake_datarefs.hpp"

using namespace mx::sim;

TEST_CASE("dataref: names")
{
  auto n = parse_dataref_name_cai("sim/a/b");
  CHECK(n.ok);
  CHECK(n.base == "sim/a/b");
  CHECK(n.count == -1);
  n = parse_dataref_name_cai("sim/a/b[3]");
  CHECK((n.ok && n.offset == 3 && n.count == 1));
  n = parse_dataref_name_cai("sim/a/b[2:4]");
  CHECK((n.ok && n.offset == 2 && n.count == 4));
  CHECK_FALSE(parse_dataref_name_cai("sim/a/b[x]").ok);
  CHECK_FALSE(parse_dataref_name_cai("sim/a/b[2:0]").ok);
  CHECK_FALSE(parse_dataref_name_cai("").ok);
}

TEST_CASE("dataref: single values, arrays, text")
{
  fake_datarefs_cai be;
  be.add_number_cai("i", dataref_types::k_int, 3);
  be.add_number_cai("fd", dataref_types::k_float | dataref_types::k_double, 1.5);
  be.add_number_cai("ro", dataref_types::k_float, 7, false);
  be.add_array_cai("arr", dataref_types::k_float_array, { 1, 2, 3, 4, 5 });
  be.add_array_cai("iarr", dataref_types::k_int_array, { 0, 0, 0 });
  be.add_text_cai("txt", "C172");

  dataref_registry_cai reg(be);
  CHECK(reg.typed_cai<int>("i").get_cai() == 3);
  CHECK(reg.typed_cai<double>("fd").get_cai() == doctest::Approx(1.5));
  CHECK(reg.typed_cai<double>("fd").set_cai(2.25));
  CHECK(be.entry_cai("fd")->values.front() == doctest::Approx(2.25));

  // read-only
  CHECK_FALSE(reg.typed_cai<float>("ro").set_cai(1.0f));
  CHECK(be.entry_cai("ro")->values.front() == doctest::Approx(7));

  // arrays and ranges
  CHECK(reg.get_cai("arr")->array_size_cai() == 5);
  CHECK(reg.typed_cai<std::vector<float>>("arr").get_cai().size() == 5);
  CHECK(reg.get_cai("arr[1:2]")->numbers_cai() == std::vector<double>{ 2, 3 });
  CHECK(reg.get_cai("arr[4]")->number_cai() == doctest::Approx(5));
  CHECK(reg.get_cai("arr[9]")->numbers_cai().empty());
  CHECK(reg.get_cai("arr[1:2]")->set_number_cai(9));   // one value -> every element of the range
  CHECK(be.entry_cai("arr")->values == std::vector<double>{ 1, 9, 9, 4, 5 });
  CHECK(reg.typed_cai<std::vector<int>>("iarr").set_cai({ 1, 2, 3 }));
  CHECK(be.entry_cai("iarr")->values == std::vector<double>{ 1, 2, 3 });
  CHECK(reg.get_cai("arr")->to_text_cai() == "1,9,9,4,5");

  // text
  CHECK(reg.typed_cai<std::string>("txt").get_cai() == "C172");
  CHECK(reg.typed_cai<std::string>("txt").set_cai("B738"));
  CHECK(reg.typed_cai<std::string>("txt").get_cai() == "B738");

  // missing
  CHECK_FALSE(reg.get_cai("nope")->is_found_cai());
  CHECK(reg.get_cai("nope")->number_cai(-1) == doctest::Approx(-1));
  CHECK(reg.get_cai("nope")->to_text_cai() == "(not found)");

  // found later after a refresh (e.g. another plugin made it)
  CHECK_FALSE(reg.get_cai("late")->is_found_cai());
  be.add_number_cai("late", dataref_types::k_int, 5);
  CHECK_FALSE(reg.get_cai("late")->is_found_cai());   // remembered as missing until a refresh
  reg.refresh_all_cai();
  CHECK(reg.get_cai("late")->number_cai() == doctest::Approx(5));
}

TEST_CASE("dataref: registry is main thread only")
{
  fake_datarefs_cai    be;
  dataref_registry_cai reg(be);
  dataref_cai*         from_thread = reinterpret_cast<dataref_cai*>(1);
  std::thread          t([&] { from_thread = reg.get_cai("x"); });
  t.join();
  CHECK(from_thread == nullptr);
  CHECK(reg.get_cai("x") != nullptr);
}

TEST_CASE("dataref: ramp")
{
  fake_datarefs_cai be;
  be.add_number_cai("v", dataref_types::k_double, 0);
  be.add_array_cai("a", dataref_types::k_float_array, { 0, 10 });
  dataref_registry_cai reg(be);

  dataref_ramp_cai ramp(*reg.get_cai("v"), { 100 }, 10.0);
  CHECK_FALSE(ramp.update_cai(0.0));
  CHECK_FALSE(ramp.update_cai(5.0));
  CHECK(be.entry_cai("v")->values.front() == doctest::Approx(50));
  CHECK(ramp.update_cai(11.0));
  CHECK(be.entry_cai("v")->values.front() == doctest::Approx(100));

  dataref_ramp_cai arr(*reg.get_cai("a"), { 20 }, 2.0);
  arr.update_cai(0.0);
  arr.update_cai(1.0);
  CHECK(be.entry_cai("a")->values == std::vector<double>{ 10, 15 });

  dataref_ramp_cai now(*reg.get_cai("v"), { 1 }, 0.0);
  CHECK(now.update_cai(0.0));
  CHECK(be.entry_cai("v")->values.front() == doctest::Approx(1));
}
