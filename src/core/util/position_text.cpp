// =====================================================================================
// core/util/position_text.cpp
// Developer: Snagar.Dev
// build 78: see position_text.hpp.
// =====================================================================================

#include "core/util/position_text.hpp"
#include "core/util/number_parse.hpp"

#include <cctype>
#include <cmath>
#include <vector>

namespace mx::util
{
namespace
{

constexpr double k_max_lat     = 90.0;
constexpr double k_max_lon     = 180.0;
constexpr double k_minutes_max = 60.0;
constexpr int    k_max_parts   = 3;   // degrees, minutes, seconds

struct token
{
  bool   is_letter{ false };
  char   letter{ 0 };   // N S E W
  double number{ 0.0 };
  bool   negative{ false };
};

std::vector<token> tokens_cai(std::string_view text)
{
  std::vector<token> list;
  std::size_t        index = 0;
  while (index < text.size())
  {
    const char current = text[index];
    const bool digit   = std::isdigit(static_cast<unsigned char>(current)) != 0;
    const bool minus   = current == '-' && index + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[index + 1])) != 0 &&
                       (index == 0 || std::isdigit(static_cast<unsigned char>(text[index - 1])) == 0);
    if (digit || minus || (current == '.' && index + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[index + 1])) != 0))
    {
      std::size_t end = index + (minus ? 1 : 0);
      while (end < text.size() && (std::isdigit(static_cast<unsigned char>(text[end])) != 0 || text[end] == '.'))
        ++end;
      token       number_token;
      const char* cursor = text.data() + index;
      number_token.negative = minus;
      if (!parse_double_cai(cursor, text.data() + end, number_token.number))   // locale-free
        return {};
      list.push_back(number_token);
      index = end;
      continue;
    }
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(current)));
    if (upper == 'N' || upper == 'S' || upper == 'E' || upper == 'W')
    {
      // a lone letter only: "N" in "North" or "Lat" words are not hemispheres
      const bool letter_before = index > 0 && std::isalpha(static_cast<unsigned char>(text[index - 1])) != 0;
      const bool letter_after  = index + 1 < text.size() && std::isalpha(static_cast<unsigned char>(text[index + 1])) != 0;
      if (!letter_before && !letter_after)
      {
        token letter_token;
        letter_token.is_letter = true;
        letter_token.letter    = upper;
        list.push_back(letter_token);
      }
    }
    ++index;
  }
  return list;
}

// degrees [minutes [seconds]] to decimal degrees; nothing when minutes / seconds are out of range
std::optional<double> degrees_cai(const std::vector<token>& parts, bool negative)
{
  if (parts.empty() || static_cast<int>(parts.size()) > k_max_parts)
    return std::nullopt;
  double value = std::abs(parts[0].number);
  if (parts.size() >= 2)
  {
    if (parts[1].number < 0.0 || parts[1].number >= k_minutes_max)
      return std::nullopt;
    value += parts[1].number / k_minutes_max;
  }
  if (parts.size() >= 3)
  {
    if (parts[2].number < 0.0 || parts[2].number >= k_minutes_max)
      return std::nullopt;
    value += parts[2].number / (k_minutes_max * k_minutes_max);
  }
  return (negative || parts[0].negative) ? -value : value;
}

std::optional<lat_lon> checked_cai(double lat, double lon)
{
  if (std::abs(lat) > k_max_lat || std::abs(lon) > k_max_lon)
    return std::nullopt;
  return lat_lon{ lat, lon };
}

struct group
{
  char               letter{ 0 };
  std::vector<token> numbers;
};

} // namespace

std::optional<lat_lon> parse_position_cai(std::string_view text)
{
  // a map link: the position follows "@" (then the zoom: "@32.01,34.88,15z")
  const bool map_link = text.find('@') != std::string_view::npos;
  if (map_link)
    text = text.substr(text.find('@') + 1);

  const auto list = tokens_cai(text);
  if (list.empty())
    return std::nullopt;

  bool has_letter = false;
  for (const auto& item : list)
    has_letter = has_letter || item.is_letter;

  if (!has_letter)
  {
    std::vector<token> numbers(list.begin(), list.end());
    if (map_link && numbers.size() > 2)
      numbers.resize(2);
    if (numbers.size() < 2 || numbers.size() % 2 != 0 || static_cast<int>(numbers.size()) > 2 * k_max_parts)
      return std::nullopt;
    const std::size_t half = numbers.size() / 2;
    const auto        lat  = degrees_cai({ numbers.begin(), numbers.begin() + static_cast<std::ptrdiff_t>(half) }, false);
    const auto        lon  = degrees_cai({ numbers.begin() + static_cast<std::ptrdiff_t>(half), numbers.end() }, false);
    if (!lat || !lon)
      return std::nullopt;
    return checked_cai(*lat, *lon);
  }

  // with letters: the letter is before its numbers ("N32 00") or after them ("32 00 N")
  const bool         prefix = list.front().is_letter;
  std::vector<group> groups;
  group              current;
  for (const auto& item : list)
  {
    if (item.is_letter)
    {
      if (prefix)
      {
        if (current.letter != 0)
          groups.push_back(current);
        current = group{ item.letter, {} };
      }
      else
      {
        current.letter = item.letter;
        groups.push_back(current);
        current = group{};
      }
    }
    else
      current.numbers.push_back(item);
  }
  if (prefix && current.letter != 0)
    groups.push_back(current);
  if (groups.size() != 2)
    return std::nullopt;

  std::optional<double> lat;
  std::optional<double> lon;
  for (const auto& part : groups)
  {
    const bool is_lat   = part.letter == 'N' || part.letter == 'S';
    const bool negative = part.letter == 'S' || part.letter == 'W';
    auto&      target   = is_lat ? lat : lon;
    if (target)
      return std::nullopt;   // two latitudes
    target = degrees_cai(part.numbers, negative);
    if (!target)
      return std::nullopt;
  }
  if (!lat || !lon)
    return std::nullopt;
  return checked_cai(*lat, *lon);
}

} // namespace mx::util
