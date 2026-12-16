// =====================================================================================
// core/util/number_parse.cpp
// Developer: Snagar.Dev
//
// Role:
//   Locale-free number reading (see number_parse.hpp).
// =====================================================================================

#include "core/util/number_parse.hpp"

#include <cmath>

namespace mx::util
{

void skip_spaces_cai(const char*& p, const char* end)
{
  while (p < end && (*p == ' ' || *p == '\t'))
    ++p;
}

bool parse_float_cai(const char*& p, const char* end, float& out)
{
  skip_spaces_cai(p, end);
  const char* q        = p;
  bool        negative = false;
  if (q < end && (*q == '+' || *q == '-'))
    negative = *q++ == '-';
  double value  = 0.0;
  bool   digits = false;
  while (q < end && *q >= '0' && *q <= '9')
  {
    value  = value * 10.0 + (*q++ - '0');
    digits = true;
  }
  if (q < end && *q == '.')
  {
    ++q;
    double scale = 0.1;
    while (q < end && *q >= '0' && *q <= '9')
    {
      value += (*q++ - '0') * scale;
      scale *= 0.1;
      digits = true;
    }
  }
  if (!digits)
    return false;
  if (q < end && (*q == 'e' || *q == 'E'))
  {
    const char* e       = q + 1;
    bool        neg_exp = false;
    if (e < end && (*e == '+' || *e == '-'))
      neg_exp = *e++ == '-';
    int  exp     = 0;
    bool any_exp = false;
    while (e < end && *e >= '0' && *e <= '9' && exp < 400)
    {
      exp     = exp * 10 + (*e++ - '0');
      any_exp = true;
    }
    if (any_exp)
    {
      value *= std::pow(10.0, neg_exp ? -exp : exp);
      q = e;
    }
  }
  out = static_cast<float>(negative ? -value : value);
  p   = q;
  return true;
}

bool parse_uint_cai(const char*& p, const char* end, std::uint32_t& out)
{
  skip_spaces_cai(p, end);
  const char*   q     = p;
  std::uint64_t value = 0;
  while (q < end && *q >= '0' && *q <= '9' && value <= 0xFFFFFFFFull)
    value = value * 10 + static_cast<std::uint64_t>(*q++ - '0');
  if (q == p || value > 0xFFFFFFFFull)
    return false;
  out = static_cast<std::uint32_t>(value);
  p   = q;
  return true;
}

std::string_view next_word_cai(const char*& p, const char* end)
{
  skip_spaces_cai(p, end);
  const char* start = p;
  while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
    ++p;
  return std::string_view(start, static_cast<std::size_t>(p - start));
}

void next_line_cai(const char*& p, const char* end)
{
  while (p < end && *p != '\n')
    ++p;
  if (p < end)
    ++p;
}

} // namespace mx::util
