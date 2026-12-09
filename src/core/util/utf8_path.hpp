#pragma once
// =====================================================================================
// core/util/utf8_path.hpp
// Developer: Snagar.Dev
//
// Role:
//   Converts between std::filesystem::path and UTF-8 text, the same way on every
//   platform. On Windows, path::string() uses the local code page and breaks non-ASCII
//   names, so all Mission-X code uses these two functions instead.
//
// Functions:
//   to_utf8_cai()   - path -> UTF-8 text (for logs, reports and JSON).
//   from_utf8_cai() - UTF-8 text -> path (for opening files).
// =====================================================================================

#include <filesystem>
#include <string>
#include <string_view>

namespace mx::util
{

// Path -> UTF-8 text.
inline std::string to_utf8_cai(const std::filesystem::path& p)
{
  const std::u8string u8 = p.u8string();
  return std::string(u8.begin(), u8.end());
}

// UTF-8 text -> path.
inline std::filesystem::path from_utf8_cai(std::string_view text)
{
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

} // namespace mx::util
