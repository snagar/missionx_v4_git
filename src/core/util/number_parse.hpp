#pragma once
// =====================================================================================
// core/util/number_parse.hpp
// Developer: Snagar.Dev
//
// Role:
//   Fast, locale-free number reading from text in memory (the OBJ8 reader, step 14b-1).
//   Not std::from_chars (its float form is missing on older macOS compilers) and not
//   strtof (it follows the user's locale: "1,5" vs "1.5").
//
// Each function reads at "p" (after spaces / tabs), stops at "end", and moves "p" past the
// number. On no number it returns false and leaves "p" at the first character that is
// not a space.
//
// Functions:
//   skip_spaces_cai()  - past spaces and tabs (not line ends).
//   parse_double_cai() - [+-]digits[.digits][e[+-]digits] (apt.dat positions, DB1a)
//   parse_float_cai()  - the same, as float
//   parse_int_cai()    - [+-]digits (DB1a)
//   parse_uint_cai()   - digits
//   next_word_cai()    - the next word (up to a space, tab or line end).
//   next_line_cai()    - past the line end.
// =====================================================================================

#include <cstdint>
#include <string_view>

namespace mx::util
{

void             skip_spaces_cai(const char*& p, const char* end);
bool             parse_double_cai(const char*& p, const char* end, double& out);
bool             parse_float_cai(const char*& p, const char* end, float& out);
bool             parse_uint_cai(const char*& p, const char* end, std::uint32_t& out);
bool             parse_int_cai(const char*& p, const char* end, std::int64_t& out);
std::string_view next_word_cai(const char*& p, const char* end);
void             next_line_cai(const char*& p, const char* end);

} // namespace mx::util
