#pragma once
// =====================================================================================
// core/activation/features.hpp
// Developer: Snagar.Dev
//
// Role:
//   Which features are available: Free features always, Pro features only after the
//   user activates them with a Pro activation code (CODING_STANDARD 13: never say
//   "licence" to users).
//
//   For now there is no activation code yet: the CMake option MX_DEV_PRO (ON in
//   development builds) turns all Pro features on. Real activation replaces it later;
//   every caller already asks has_feature_cai(), so nothing else changes then.
//
// Functions:
//   has_feature_cai() - true when the feature can be used now.
//   feature_name_cai() - a short name for messages ("Designer").
// =====================================================================================

namespace mx::activation
{

// The features that need a check. Free features are not listed.
enum class feature
{
  designer,   // Pro: the Designer screens
  map_cues,   // Pro: 2D map cues on X-Plane's map in a normal flight (step 15)
};

// True when the feature can be used now.
inline bool has_feature_cai(feature /*f*/)
{
#if defined(MX_DEV_PRO) && MX_DEV_PRO
  return true;
#else
  return false;   // no activation code support yet
#endif
}

// A short name for messages.
inline const char* feature_name_cai(feature f)
{
  switch (f)
  {
    case feature::designer: return "Designer";
    case feature::map_cues: return "2D map cues";
  }
  return "";
}

} // namespace mx::activation
