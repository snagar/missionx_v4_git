// =====================================================================================
// src/core/weather/weather_sets.cpp
// Developer: Snagar.Dev
//
// Role: build 114: the predefined weather sets for X-Plane 12, taken from Mission-X v3
//       (data_manager.cpp, mapWeatherPreDefinedStrct_xp12; Snagar's own values). The
//       change_mode dataref is left out here: it is chosen apart (as in v3).
// =====================================================================================

#include "core/weather/weather_sets.hpp"

namespace mx::weather
{

const std::vector<weather_set>& weather_sets_cai()
{
  static const std::vector<weather_set> k_sets = {
    { "Clear",
      {
        { "sim/weather/region/cloud_base_msl_m", "3048.,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "3657.600098,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "-9.852451,-11.631691,-13.359358,-15.271917,-17.424232,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0" },
        { "sim/weather/region/runway_friction", "0" },
        { "sim/weather/region/shear_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/visibility_reported_sm", "40." },
        { "sim/weather/region/wind_altitude_msl_m", "1246.90918,2493.818359,3740.727295,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
        { "sim/weather/region/variability_pct", "0." },
      } },
    { "Few clouds",
      {
        { "sim/weather/region/cloud_base_msl_m", "3053.486328,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.25,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "4272.686523,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "-4.341856,-6.121095,-7.848763,-9.761321,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0" },
        { "sim/weather/region/runway_friction", "1" },
        { "sim/weather/region/shear_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.5" },
        { "sim/weather/region/visibility_reported_sm", "30." },
        { "sim/weather/region/wind_altitude_msl_m", "1246.90918,2493.818359,3740.727295,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Scattered",
      {
        { "sim/weather/region/cloud_base_msl_m", "2139.086426,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.5,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "3663.086426,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "-0.049025,-1.828264,-3.555932,-5.468491,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0" },
        { "sim/weather/region/runway_friction", "0" },
        { "sim/weather/region/shear_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.75" },
        { "sim/weather/region/visibility_reported_sm", "25." },
        { "sim/weather/region/wind_altitude_msl_m", "1524.,4572.,9144.,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "180.,225.,270.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "1.028889,2.057778,4.115556,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Broken",
      {
        { "sim/weather/region/cloud_base_msl_m", "1224.686401,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.75,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "4272.686523,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "4.245509,2.466269,0.738602,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0.05" },
        { "sim/weather/region/runway_friction", "1" },
        { "sim/weather/region/shear_direction_degt", "3.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.771667,0.257222,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.04,0.02,0.01,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.75" },
        { "sim/weather/region/visibility_reported_sm", "15." },
        { "sim/weather/region/wind_altitude_msl_m", "1524.,4572.,9144.,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "180.,225.,270.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "1.028889,2.057778,4.115556,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Overcast",
      {
        { "sim/weather/region/cloud_base_msl_m", "615.086426,2443.886475,9144." },
        { "sim/weather/region/cloud_coverage_percent", "1.,0.5,0." },
        { "sim/weather/region/cloud_tops_msl_m", "2443.886475,4882.286621,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "4.881948,3.102708,1.375041,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0.1" },
        { "sim/weather/region/runway_friction", "2" },
        { "sim/weather/region/shear_direction_degt", "3.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.771667,0.257222,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.04,0.02,0.01,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.25" },
        { "sim/weather/region/visibility_reported_sm", "3." },
        { "sim/weather/region/wind_altitude_msl_m", "1524.,4572.,9144.,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "180.,225.,270.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "2.057778,4.115556,8.231112,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Low visibility",
      {
        { "sim/weather/region/cloud_base_msl_m", "127.406403,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "1.,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "1346.606445,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "5.384088,3.604848,1.877181,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0.2" },
        { "sim/weather/region/runway_friction", "4" },
        { "sim/weather/region/shear_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.25" },
        { "sim/weather/region/visibility_reported_sm", "2." },
        { "sim/weather/region/wind_altitude_msl_m", "1246.90918,2493.818359,3740.727295,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Foggy",
      {
        { "sim/weather/region/cloud_base_msl_m", "66.446404,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "1.,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "1895.24646,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "2.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "5.384088,3.604848,1.877181,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/rain_percent", "0.25" },
        { "sim/weather/region/runway_friction", "5" },
        { "sim/weather/region/shear_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "15.,8.57597,2.340051,-4.561029,-12.324462,-21.186596,-31.632307,-44.455326,-52.249184,-56.5" },
        { "sim/weather/region/turbulence", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.25" },
        { "sim/weather/region/visibility_reported_sm", "0.454545" },
        { "sim/weather/region/wind_altitude_msl_m", "1246.90918,2493.818359,3740.727295,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "0.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Rain showers",
      {
        { "sim/weather/region/cloud_base_msl_m", "615.086426,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.5,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "10668.,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "3.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "21.278284,19.499044,14.707237,6.370302,-3.008983,-13.716393,-26.338127,-41.833912,-50.783924,-55.503914" },
        { "sim/weather/region/rain_percent", "1." },
        { "sim/weather/region/runway_friction", "6" },
        { "sim/weather/region/shear_direction_degt", "3.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.771667,0.257222,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "30.,22.240204,14.707238,6.370302,-3.008983,-13.716393,-26.338127,-41.833912,-51.253098,-56.5" },
        { "sim/weather/region/turbulence", "0.04,0.02,0.01,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.25" },
        { "sim/weather/region/visibility_reported_sm", "25." },
        { "sim/weather/region/wind_altitude_msl_m", "1524.,4572.,9144.,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "180.,225.,270.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "2.057778,4.115556,8.231112,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
    { "Stormy",
      {
        { "sim/weather/region/cloud_base_msl_m", "615.086426,6096.,9144." },
        { "sim/weather/region/cloud_coverage_percent", "0.75,0.,0." },
        { "sim/weather/region/cloud_tops_msl_m", "13716.,6705.600098,9753.600586" },
        { "sim/weather/region/cloud_type", "3.,2.,2." },
        { "sim/weather/region/dewpoint_deg_c", "16.555349,14.77611,10.584842,2.726525,-6.114142,-16.206459,-28.102854,-42.707718,-51.272343,-55.835941" },
        { "sim/weather/region/rain_percent", "1" },
        { "sim/weather/region/runway_friction", "6" },
        { "sim/weather/region/shear_direction_degt", "3.,0.,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/shear_speed_msc", "0.771667,0.257222,0.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/temperatures_aloft_deg_c", "25.,17.685459,10.584842,2.726525,-6.114142,-16.206459,-28.102854,-42.707718,-51.585125,-56.5" },
        { "sim/weather/region/turbulence", "0.04,0.02,0.01,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/variability_pct", "0.5" },
        { "sim/weather/region/visibility_reported_sm", "25" },
        { "sim/weather/region/wind_altitude_msl_m", "1524.,4572.,9144.,4987.636719,6234.545898,7481.45459,8728.363281,9975.273438,11222.182617,12469.091797" },
        { "sim/weather/region/wind_direction_degt", "180.,225.,270.,0.,0.,0.,0.,0.,0.,0." },
        { "sim/weather/region/wind_speed_msc", "3.086667,6.173334,12.346667,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444,-0.514444" },
      } },
  };
  return k_sets;
}

} // namespace mx::weather

namespace mx::weather
{

std::vector<std::string> weather_dataref_names_cai()
{
  std::vector<std::string> names;
  for (const auto& [name, value] : weather_sets_cai().front().values)
    names.push_back(name);
  return names;
}

namespace
{
// the n-th set bit of "mask" (of "count" bits; 0 = all), by the seed
int pick_bit_cai(unsigned mask, int count, std::uint32_t seed)
{
  std::vector<int> bits;
  for (int each = 0; each < count; ++each)
    if (mask == 0u || (mask & (1u << each)) != 0u)
      bits.push_back(each);
  // a small mix so near seeds give different picks
  std::uint32_t mixed = seed * 2654435761u;
  mixed ^= mixed >> 16;
  return bits[mixed % bits.size()];
}
} // namespace

mission_weather pick_weather_cai(std::uint16_t sets, std::uint8_t modes, std::uint32_t seed)
{
  const int       set_index = pick_bit_cai(sets, k_weather_set_count, seed);
  mission_weather picked;
  picked.name        = weather_sets_cai()[static_cast<std::size_t>(set_index)].name;
  picked.values      = weather_sets_cai()[static_cast<std::size_t>(set_index)].values;
  picked.change_mode = pick_bit_cai(modes, k_change_mode_count, seed + 1u);
  return picked;
}

} // namespace mx::weather
