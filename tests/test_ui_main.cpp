// =====================================================================================
// tests/test_ui_main.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 63 fix3: the entry point of the UI test program (missionx_ui_tests). The UI tests
//   run Dear ImGui without a window (tests/ui_harness.hpp) and feed it mouse input.
//
// Run:
//   missionx_ui_tests                     all UI tests
//   missionx_ui_tests -tc="plate*"        only tests whose name starts with "plate"
// =====================================================================================

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
