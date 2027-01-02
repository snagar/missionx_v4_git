// =====================================================================================
// src/core/flightplan/plan_advanced.cpp
// Developer: Snagar.Dev
//
// Role: see plan_advanced.hpp (build 109).
// =====================================================================================

#include "core/flightplan/plan_advanced.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <random>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/flightplan/simbrief.hpp"

namespace mx::flightplan
{

namespace
{

constexpr int k_days_in_year    = 365;
constexpr int k_minutes_per_day = 24 * 60;
constexpr int k_minute_step     = 5;   // a picked time: on a 5-minute step ("10:35")
constexpr int k_max_crew        = 20;

constexpr std::array<int, 12>         k_month_days  = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
constexpr std::array<const char*, 12> k_month_names = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// 0-based month and 1-based day -> day of the year (no leap years: the sim's day 1..365)
int day_of_year_cai(int month, int day)
{
  int days = 0;
  for (int index = 0; index < month; ++index)
    days += k_month_days[static_cast<std::size_t>(index)];
  return days + day;
}

// day of the year -> 0-based month and 1-based day
std::pair<int, int> month_and_day_cai(int day_of_year)
{
  int left = std::clamp(day_of_year, 1, k_days_in_year);
  for (int month = 0; month < 12; ++month)
  {
    const int days = k_month_days[static_cast<std::size_t>(month)];
    if (left <= days)
      return { month, left };
    left -= days;
  }
  return { 11, 31 };
}

// a minute of the day -> the start time (the day moves when the minute runs past midnight)
mission::mission_info::start_time_info time_info_cai(int day_of_year, int minute_of_day)
{
  while (minute_of_day < 0)
  {
    minute_of_day += k_minutes_per_day;
    day_of_year -= 1;
  }
  while (minute_of_day >= k_minutes_per_day)
  {
    minute_of_day -= k_minutes_per_day;
    day_of_year += 1;
  }
  if (day_of_year < 1)
    day_of_year += k_days_in_year;
  if (day_of_year > k_days_in_year)
    day_of_year -= k_days_in_year;
  mission::mission_info::start_time_info info;
  info.day_of_year = day_of_year;
  info.hour        = minute_of_day / 60;
  info.minute      = minute_of_day % 60;
  return info;
}

// "2026-12-30T18:55Z" -> the day of the year and the minute of the day (Zulu)
std::optional<std::pair<int, int>> read_departure_cai(const std::string& text)
{
  const auto parts = departure_parts_cai(text);
  if (!parts)
    return std::nullopt;
  return std::pair<int, int>{ parts->day_of_year, parts->hour * 60 + parts->minute };
}

// the hours of a part of the day: the first hour and how many hours
std::pair<int, int> part_hours_cai(day_part part)
{
  switch (part)
  {
    case day_part::morning:   return { 6, 6 };
    case day_part::afternoon: return { 12, 5 };
    case day_part::evening:   return { 17, 4 };
    case day_part::night:     return { 21, 9 };   // runs past midnight, to 05:59
  }
  return { 0, 24 };
}

// build 111: a random minute in one of the chosen parts (each 5-minute step as likely); no part
// chosen: any hour
int random_minute_in_parts_cai(std::mt19937& rng, std::uint8_t parts)
{
  std::vector<std::pair<int, int>> spans;
  for (int part = 0; part < k_day_part_count; ++part)
    if ((parts & (1u << part)) != 0)
      spans.push_back(part_hours_cai(static_cast<day_part>(part)));
  if (spans.empty())
    spans.emplace_back(0, 24);
  int steps = 0;
  for (const auto& [first, hours] : spans)
    steps += hours * 60 / k_minute_step;
  int step = std::uniform_int_distribution<int>(0, steps - 1)(rng);
  for (const auto& [first, hours] : spans)
  {
    const int in_span = hours * 60 / k_minute_step;
    if (step < in_span)
      return (first * 60 + step * k_minute_step) % k_minutes_per_day;
    step -= in_span;
  }
  return 0;
}

std::string lower_cai(std::string text)
{
  for (auto& letter : text)
    letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  return text;
}

} // namespace

std::string advanced_to_json_cai(const advanced_options& options)
{
  const nlohmann::json doc = {
    { "time", static_cast<int>(options.time) },
    { "exact_day_of_year", options.exact_day_of_year },
    { "exact_hour", options.exact_hour },
    { "exact_minute", options.exact_minute },
    { "months", options.months },
    { "parts", options.parts },   // 111
    { "weight_on", options.weight_on },
    { "crew", options.crew },
    { "crew_kg", options.crew_kg },
    { "own_payload", options.own_payload },
    { "payload_kg", options.payload_kg },
    { "simbrief_payload", options.simbrief_payload },
    { "simbrief_fuel", options.simbrief_fuel },
    { "own_fuel", options.own_fuel },   // build 110
    { "fuel_kg", options.fuel_kg },
    { "weather", static_cast<int>(options.weather) },   // 114
    { "weather_sets", options.weather_sets },
    { "change_modes", options.change_modes },
  };
  return doc.dump();
}

advanced_options advanced_from_json_cai(const std::string& text)
{
  advanced_options options;
  const auto doc = nlohmann::json::parse(text, nullptr, false);
  if (!doc.is_object())
    return options;
  auto lmbda_int = [&doc](const char* key, int low, int high, int fallback) {
    const auto it = doc.find(key);
    return it != doc.end() && it->is_number_integer() ? std::clamp(it->get<int>(), low, high) : fallback;
  };
  auto lmbda_bool = [&doc](const char* key, bool fallback) {
    const auto it = doc.find(key);
    return it != doc.end() && it->is_boolean() ? it->get<bool>() : fallback;
  };
  auto lmbda_kg = [&doc](const char* key, double fallback) {
    const auto it = doc.find(key);
    return it != doc.end() && it->is_number() ? std::clamp(it->get<double>(), 0.0, k_weight_max_kg) : fallback;
  };
  options.time              = static_cast<time_choice>(lmbda_int("time", 0, 5, 0));
  options.exact_day_of_year = lmbda_int("exact_day_of_year", 1, k_days_in_year, options.exact_day_of_year);
  options.exact_hour        = lmbda_int("exact_hour", 0, 23, options.exact_hour);
  options.exact_minute      = lmbda_int("exact_minute", 0, 59, options.exact_minute);
  options.months            = static_cast<std::uint16_t>(lmbda_int("months", 0, 0x0FFF, 0));
  // 111: the parts as bits; older settings: one "part" (1..4, 0 = any), "night_too" for any time
  if (doc.contains("parts"))
    options.parts = static_cast<std::uint8_t>(lmbda_int("parts", 0, 0x0F, 0));
  else if (options.time == time_choice::any_time && !lmbda_bool("night_too", false))
    options.parts = static_cast<std::uint8_t>(day_part_bit_cai(day_part::morning) | day_part_bit_cai(day_part::afternoon) | day_part_bit_cai(day_part::evening));
  else if (const int old_part = lmbda_int("part", 0, 4, 0); old_part > 0)
    options.parts = static_cast<std::uint8_t>(1u << (old_part - 1));
  options.weight_on         = lmbda_bool("weight_on", options.weight_on);
  options.crew              = lmbda_int("crew", 0, k_max_crew, options.crew);
  options.crew_kg           = lmbda_kg("crew_kg", options.crew_kg);
  options.own_payload       = lmbda_bool("own_payload", options.own_payload);
  options.payload_kg        = lmbda_kg("payload_kg", options.payload_kg);
  options.simbrief_payload  = lmbda_bool("simbrief_payload", options.simbrief_payload);
  options.simbrief_fuel     = lmbda_bool("simbrief_fuel", options.simbrief_fuel);
  options.own_fuel          = lmbda_bool("own_fuel", options.own_fuel);   // build 110
  options.fuel_kg           = lmbda_kg("fuel_kg", options.fuel_kg);
  options.weather           = static_cast<mx::weather::weather_choice>(lmbda_int("weather", 0, 2, 0));   // 114
  options.weather_sets      = static_cast<std::uint16_t>(lmbda_int("weather_sets", 0, (1 << mx::weather::k_weather_set_count) - 1, 0));
  options.change_modes      = static_cast<std::uint8_t>(lmbda_int("change_modes", 0, (1 << mx::weather::k_change_mode_count) - 1, mx::weather::k_default_change_modes));
  return options;
}

std::optional<mission::mission_info::start_time_info> pick_start_time_cai(const advanced_options& options, const flight_plan& plan, double from_lon,
                                                                          const std::tm& now_local, std::uint32_t seed)
{
  std::mt19937 rng(seed);
  switch (options.time)
  {
    case time_choice::xplane: return std::nullopt;
    case time_choice::plan_departure:
    {
      const auto departure = read_departure_cai(plan.departure_z);
      if (!departure)
        return std::nullopt;   // the plan has no departure: X-Plane's own time
      // 111 fix3: kept as Zulu (set as Zulu in X-Plane: no guess of the time zone)
      (void)from_lon;
      auto info = time_info_cai(departure->first, departure->second);
      info.zulu = true;
      return info;
    }
    case time_choice::computer:
    {
      const int day = std::clamp(now_local.tm_yday + 1, 1, k_days_in_year);
      return time_info_cai(day, now_local.tm_hour * 60 + now_local.tm_min);
    }
    case time_choice::any_time:
    {
      const int day = std::uniform_int_distribution<int>(1, k_days_in_year)(rng);
      return time_info_cai(day, random_minute_in_parts_cai(rng, options.parts));
    }
    case time_choice::exact: return time_info_cai(options.exact_day_of_year, options.exact_hour * 60 + options.exact_minute);
    case time_choice::preferred:
    {
      std::vector<int> months;
      for (int month = 0; month < 12; ++month)
        if (options.months == 0 || (options.months & (1u << month)) != 0)
          months.push_back(month);
      const int month         = months[std::uniform_int_distribution<std::size_t>(0, months.size() - 1)(rng)];
      const int day           = std::uniform_int_distribution<int>(1, k_month_days[static_cast<std::size_t>(month)])(rng);
      return time_info_cai(day_of_year_cai(month, day), random_minute_in_parts_cai(rng, options.parts));
    }
  }
  return std::nullopt;
}

std::optional<double> simbrief_kg_cai(const flight_plan& plan, const char* key)
{
  const auto it = plan.simbrief.find(key);
  if (it == plan.simbrief.end())
    return std::nullopt;
  double value = 0.0;
  if (it->is_number())
    value = it->get<double>();
  else if (it->is_string())
  {
    try
    {
      std::size_t used = 0;
      value            = std::stod(it->get<std::string>(), &used);
      if (used == 0)
        return std::nullopt;
    }
    catch (...)
    {
      return std::nullopt;
    }
  }
  else
    return std::nullopt;
  if (value < 0.0)
    return std::nullopt;
  const auto units = plan.simbrief.find(k_sb_units);
  const bool pounds = units != plan.simbrief.end() && units->is_string() && units->get<std::string>() == "lbs";
  return pounds ? value / k_lb_per_kg : value;
}

std::optional<double> start_payload_kg_cai(const advanced_options& options, const flight_plan& plan)
{
  if (!options.weight_on)
    return std::nullopt;
  double kg = static_cast<double>(std::max(0, options.crew)) * options.crew_kg;
  if (const auto simbrief = options.simbrief_payload ? simbrief_kg_cai(plan, k_sb_payload) : std::nullopt)
    kg += *simbrief;
  else if (options.own_payload)
    kg += options.payload_kg;
  return kg;
}

std::optional<double> start_fuel_kg_cai(const advanced_options& options, const flight_plan& plan)
{
  if (!options.weight_on)
    return std::nullopt;
  if (const auto simbrief = options.simbrief_fuel ? simbrief_kg_cai(plan, k_sb_block_fuel) : std::nullopt)
    return simbrief;
  if (options.own_fuel)   // build 110: your fuel (no SimBrief fuel, or not chosen)
    return options.fuel_kg;
  return std::nullopt;
}

std::optional<double> parse_weight_kg_cai(const std::string& text)
{
  const std::string lower = lower_cai(text);
  double            value = 0.0;
  std::size_t       used  = 0;
  try
  {
    value = std::stod(lower, &used);
  }
  catch (...)
  {
    return std::nullopt;
  }
  std::string unit = lower.substr(used);
  unit.erase(std::remove_if(unit.begin(), unit.end(), [](char letter) { return std::isspace(static_cast<unsigned char>(letter)) != 0; }), unit.end());
  if (unit == "lb" || unit == "lbs")
    value /= k_lb_per_kg;
  else if (!unit.empty() && unit != "kg" && unit != "kgs")
    return std::nullopt;
  if (value < 0.0 || value > k_weight_max_kg)
    return std::nullopt;
  return value;
}

std::string weight_text_cai(double kg)
{
  return fmt::format("{:.0f} kg ({:.0f} lb)", kg, kg * k_lb_per_kg);
}

std::string start_time_text_cai(const mission::mission_info::start_time_info& time)
{
  const auto [month, day] = month_and_day_cai(time.day_of_year);
  return fmt::format("{} {}, {:02}:{:02} ({})", day, k_month_names[static_cast<std::size_t>(month)], time.hour, time.minute, time.zulu.value_or(false) ? "Zulu" : "local");
}

std::optional<mission::mission_info::weather_info> pick_mission_weather_cai(const advanced_options& options, std::uint32_t seed,
                                                                             const mx::weather::dataref_values* current)
{
  mission::mission_info::weather_info weather;
  switch (options.weather)
  {
    case mx::weather::weather_choice::xplane: return std::nullopt;
    case mx::weather::weather_choice::store:
      if (current == nullptr || current->empty())
        return std::nullopt;
      weather.name   = "Saved from X-Plane";
      weather.values = *current;
      weather.change_mode = mx::weather::k_change_mode_static;
      return weather;
    case mx::weather::weather_choice::predefined:
    {
      const auto picked   = mx::weather::pick_weather_cai(options.weather_sets, options.change_modes, seed);
      weather.name        = picked.name;
      weather.values      = picked.values;
      weather.change_mode = picked.change_mode;
      return weather;
    }
  }
  return std::nullopt;
}

std::string weather_text_cai(const mission::mission_info::weather_info& weather)
{
  const int mode = std::clamp(weather.change_mode, 0, mx::weather::k_change_mode_count - 1);
  return fmt::format("{} ({})", weather.name, mx::weather::k_change_mode_names[mode]);
}

std::string advanced_summary_cai(const advanced_options& options)
{
  static constexpr std::array<const char*, 6> k_time_names = { "X-Plane's own", "the plan's departure", "the computer's", "any time", "an exact time",
                                                               "preferred months" };
  std::string text = fmt::format("Time: {}", k_time_names[static_cast<std::size_t>(options.time)]);
  if (!options.weight_on)
    text += " \xC2\xB7 Weight: X-Plane's own";
  else
  {
    text += fmt::format(" \xC2\xB7 Weight: crew {}", options.crew);
    if (options.simbrief_payload)
      text += ", SimBrief payload";
    else if (options.own_payload)
      text += ", your payload";
    if (options.simbrief_fuel)
      text += ", SimBrief fuel";
    else if (options.own_fuel)
      text += ", your fuel";
  }
  static constexpr std::array<const char*, 3> k_weather_names = { "X-Plane's own", "X-Plane's, saved", "a weather set" };
  return text + fmt::format(" \xC2\xB7 Weather: {}", k_weather_names[static_cast<std::size_t>(options.weather)]);
}

// 114 fix1: the plan's departure text
std::optional<departure_parts> departure_parts_cai(const std::string& text)
{
  int year = 0, month = 0, day = 0, hour = 0, minute = 0;
  departure_parts parts;
  if (std::sscanf(text.c_str(), "%d-%d-%dT%d:%d", &year, &month, &day, &hour, &minute) == 5)
  {
    if (month < 1 || month > 12 || day < 1 || day > 31)
      return std::nullopt;
    parts.year        = year;
    parts.day_of_year = day_of_year_cai(month - 1, std::min(day, k_month_days[static_cast<std::size_t>(month - 1)]));
  }
  else if (std::sscanf(text.c_str(), "%d:%d", &hour, &minute) == 2 && text.find('-') == std::string::npos)
  {
    const auto today  = departure_parts_cai(departure_now_zulu_cai());   // "18:55" alone: today (Zulu)
    parts.year        = today ? today->year : parts.year;
    parts.day_of_year = today ? today->day_of_year : 1;
  }
  else
    return std::nullopt;
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59)
    return std::nullopt;
  parts.hour   = hour;
  parts.minute = minute;
  return parts;
}

std::string departure_text_cai(int year, int day_of_year, int hour, int minute)
{
  int month = 0;
  int day   = std::clamp(day_of_year, 1, k_days_in_year);
  while (month < 11 && day > k_month_days[static_cast<std::size_t>(month)])
  {
    day -= k_month_days[static_cast<std::size_t>(month)];
    ++month;
  }
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}Z", year, month + 1, day, std::clamp(hour, 0, 23), std::clamp(minute, 0, 59));
}

std::string departure_now_zulu_cai()
{
  const std::time_t now = std::time(nullptr);
  std::tm           zulu{};
#if defined(_WIN32)
  gmtime_s(&zulu, &now);
#else
  gmtime_r(&now, &zulu);
#endif
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}Z", zulu.tm_year + 1900, zulu.tm_mon + 1, zulu.tm_mday, zulu.tm_hour, zulu.tm_min);
}

std::string departure_short_cai(const departure_parts& parts)
{
  static constexpr std::array<const char*, 12> k_month_names = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  int month = 0;
  int day   = parts.day_of_year;
  while (month < 11 && day > k_month_days[static_cast<std::size_t>(month)])
  {
    day -= k_month_days[static_cast<std::size_t>(month)];
    ++month;
  }
  return fmt::format("{} {} {:02}:{:02}Z", day, k_month_names[static_cast<std::size_t>(month)], parts.hour, parts.minute);
}

std::string start_time_source_cai(const advanced_options& options, const std::string& departure_z)
{
  const auto departure = departure_parts_cai(departure_z);
  const std::string plan_departure = departure ? departure_short_cai(*departure) : std::string("none");
  switch (options.time)
  {
    // 116 fix4: simple words
    case time_choice::plan_departure:
      return departure ? fmt::format("Mission start time: {} (the plan's departure time)", plan_departure)
                       : "Mission start time: X-Plane's current time (this plan has no departure time yet)";
    case time_choice::xplane:
      return departure ? fmt::format("Mission start time: X-Plane's current time (the plan's departure time, {}, is not used)", plan_departure)
                       : "Mission start time: X-Plane's current time (this plan has no departure time)";
    case time_choice::computer:  return "Mission start time: your computer's date and time (Advanced settings)";
    case time_choice::any_time:  return "Mission start time: a random day and time (Advanced settings)";
    case time_choice::exact:     return "Mission start time: the day and time you set (Advanced settings)";
    case time_choice::preferred: return "Mission start time: a time in your preferred months (Advanced settings)";
  }
  return {};
}

} // namespace mx::flightplan
