#pragma once
// =====================================================================================
// core/activation/features.hpp
// Developer: Snagar.Dev
//
// Role:
//   Which features need a check. Build 100: only the Designer screens; everything else in
//   Mission-X (missions, generate, flight plans, approaches, the map, the 2D map cues) is open
//   to everybody. The Designer opens with a Designer access code (core/activation), or in the
//   internal build (CMake MX_INTERNAL=ON, never published).
//
// Functions:
//   has_feature_cai()  - true when the feature can be used now.
//   feature_name_cai() - a short name for messages ("Designer").
// =====================================================================================

#include "core/activation/activation.hpp"

namespace mx::activation
{

// The features that need a check.
enum class feature
{
  designer,   // the Designer screens (Designer window, Outline, Inspector, their settings)
};

// True when the feature can be used now.
inline bool has_feature_cai(feature which)
{
  switch (which)
  {
    case feature::designer: return designer_open_cai();
  }
  return false;
}

// A short name for messages.
inline const char* feature_name_cai(feature which)
{
  switch (which)
  {
    case feature::designer: return "Designer";
  }
  return "";
}

} // namespace mx::activation
