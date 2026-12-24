#pragma once
// =====================================================================================
// core/util/position_text.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 78: reads a position from pasted text ("Paste position" beside the position fields).
//   Accepts:
//     "32.0114, 34.8867"  "32.0114 34.8867"  "-33.9 151.2"
//     "N32.0114 E034.8867"  "32.0114N 34.8867E"  "32.0114 N, 34.8867 E"
//     "32°00'41.0\"N 34°53'12.1\"E"  "32 00 41 N 34 53 12 E"  "N32°00.68' E034°53.20'"
//     "32 00 41, 34 53 12" (degrees minutes seconds without letters)
//     a map link with "@lat,lon" (Google Maps)
//   Longitude first is fine when the letters say so ("E034.8867 N32.0114").
// =====================================================================================

#include <optional>
#include <string_view>

namespace mx::util
{

struct lat_lon
{
  double lat{ 0.0 };
  double lon{ 0.0 };
};

// The position in the text, or nothing when it can't be read or is out of range.
std::optional<lat_lon> parse_position_cai(std::string_view text);

} // namespace mx::util
