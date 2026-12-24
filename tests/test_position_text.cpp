// =====================================================================================
// tests/test_position_text.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 78: "Paste position": reading a position from pasted text.
// =====================================================================================

#include <doctest/doctest.h>

#include "core/util/position_text.hpp"

using mx::util::parse_position_cai;

namespace
{
constexpr double k_close = 1e-4;

void check_position_cai(const char* text, double lat, double lon)
{
  CAPTURE(text);
  const auto position = parse_position_cai(text);
  REQUIRE(position.has_value());
  CHECK(position->lat == doctest::Approx(lat).epsilon(k_close));
  CHECK(position->lon == doctest::Approx(lon).epsilon(k_close));
}
} // namespace

TEST_CASE("paste position: decimal, letters, degrees minutes seconds, map links (build 78)")
{
  check_position_cai("32.0114, 34.8867", 32.0114, 34.8867);
  check_position_cai("32.0114 34.8867", 32.0114, 34.8867);
  check_position_cai("-33.9461, 151.1772", -33.9461, 151.1772);
  check_position_cai("N32.0114 E034.8867", 32.0114, 34.8867);
  check_position_cai("32.0114N 34.8867E", 32.0114, 34.8867);
  check_position_cai("33.9461 S, 151.1772 E", -33.9461, 151.1772);
  check_position_cai("45.5 N 122.6 W", 45.5, -122.6);
  check_position_cai("32\xC2\xB0" "00'41.0\"N 34\xC2\xB0" "53'12.1\"E", 32.011389, 34.886694);
  check_position_cai("32 00 41 N 34 53 12 E", 32.011389, 34.886667);
  check_position_cai("N32\xC2\xB0" "00.68' E034\xC2\xB0" "53.20'", 32.011333, 34.886667);
  check_position_cai("32 00 41, 34 53 12", 32.011389, 34.886667);
  check_position_cai("E034.8867 N32.0114", 32.0114, 34.8867);
  check_position_cai("https://www.google.com/maps/@32.0114,34.8867,15z", 32.0114, 34.8867);
  check_position_cai("Lat: 32.0114, Lon: 34.8867", 32.0114, 34.8867);

  CHECK_FALSE(parse_position_cai("").has_value());
  CHECK_FALSE(parse_position_cai("hello").has_value());
  CHECK_FALSE(parse_position_cai("32.0114").has_value());
  CHECK_FALSE(parse_position_cai("95.0, 34.0").has_value());      // latitude out of range
  CHECK_FALSE(parse_position_cai("32 75 00 N 34 00 00 E").has_value());   // 75 minutes
  CHECK_FALSE(parse_position_cai("N32 N34").has_value());          // two latitudes
}
