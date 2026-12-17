#pragma once
// =====================================================================================
// core/db/text_lines.hpp
// Developer: Snagar.Dev
//
// Role:
//   Line-by-line reading of large text files in blocks (apt.dat, earth_nav.dat; DB1a).
//   Lines are handed out without their "\r\n" / "\n". A line that crosses a block border
//   is joined before it is handed out.
//
// Functions:
//   for_each_line_cai()       - lines of text in memory
//   for_each_file_line_cai()  - lines of a file, read block_size bytes at a time
//   The callback returns false to stop. Both return false when stopped (callback or the
//   stop flag) or when the file cannot be read.
// =====================================================================================

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string_view>
#include <vector>

namespace mx::db
{

using line_fn = std::function<bool(std::string_view line)>;

bool for_each_line_cai(std::string_view text, const line_fn& fn, const std::atomic<bool>* stop = nullptr);
bool for_each_file_line_cai(const std::filesystem::path& file, std::size_t block_size, const line_fn& fn, const std::atomic<bool>* stop = nullptr);

// The words of a line (split on spaces and tabs).
void split_words_cai(std::string_view line, std::vector<std::string_view>& out);

} // namespace mx::db
