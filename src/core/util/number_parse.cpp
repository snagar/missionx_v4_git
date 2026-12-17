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

namespace
{
// Exact powers of ten (all of these are exact doubles), so most numbers need no pow().
constexpr double k_pow10[] = { 1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                               1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };
constexpr int    k_pow10_count = static_cast<int>(sizeof(k_pow10) / sizeof(k_pow10[0]));
} // namespace

void skip_spaces_cai(const char*& p, const char* end)
{
  while (p < end && (*p == ' ' || *p == '\t'))
    ++p;
}

bool parse_double_cai(const char*& p, const char* end, double& out)
{
  skip_spaces_cai(p, end);
  const char* q        = p;
  bool        negative = false;
  if (q < end && (*q == '+' || *q == '-'))
    negative = *q++ == '-';
  // Digits are gathered as one whole number (up to 18 digits) and scaled once, so
  // "146.76172123" keeps all its digits (lat/lon in apt.dat need ~1e-8 degrees).
  std::uint64_t mantissa  = 0;
  int           kept      = 0;      // digits stored in mantissa
  int           exp10     = 0;      // power of ten to apply to mantissa
  bool          digits    = false;
  while (q < end && *q >= '0' && *q <= '9')
  {
    if (kept < 18)
    {
      mantissa = mantissa * 10 + static_cast<std::uint64_t>(*q - '0');
      if (mantissa != 0)
        ++kept;
    }
    else
      ++exp10;   // digits past 18 only move the scale
    ++q;
    digits = true;
  }
  if (q < end && *q == '.')
  {
    ++q;
    while (q < end && *q >= '0' && *q <= '9')
    {
      if (kept < 18)
      {
        mantissa = mantissa * 10 + static_cast<std::uint64_t>(*q - '0');
        if (mantissa != 0)
          ++kept;
        --exp10;
      }
      ++q;
      digits = true;
    }
  }
  double value = static_cast<double>(mantissa);
  if (exp10 != 0)
  {
    const int n = exp10 < 0 ? -exp10 : exp10;
    const double scale = n < k_pow10_count ? k_pow10[n] : std::pow(10.0, n);
    value = exp10 < 0 ? value / scale : value * scale;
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
  out = negative ? -value : value;
  p   = q;
  return true;
}

bool parse_float_cai(const char*& p, const char* end, float& out)
{
  double value = 0.0;
  if (!parse_double_cai(p, end, value))
    return false;
  out = static_cast<float>(value);
  return true;
}

bool parse_int_cai(const char*& p, const char* end, std::int64_t& out)
{
  skip_spaces_cai(p, end);
  const char* q        = p;
  bool        negative = false;
  if (q < end && (*q == '+' || *q == '-'))
    negative = *q++ == '-';
  const char*   digits_start = q;
  std::uint64_t value        = 0;
  while (q < end && *q >= '0' && *q <= '9' && value < (1ull << 62))
    value = value * 10 + static_cast<std::uint64_t>(*q++ - '0');
  if (q == digits_start)
    return false;
  const auto v = static_cast<std::int64_t>(value);
  out          = negative ? -v : v;
  p            = q;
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
