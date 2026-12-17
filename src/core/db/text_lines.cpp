// =====================================================================================
// core/db/text_lines.cpp
// Developer: Snagar.Dev
//
// Role:
//   Block-wise line reading (see text_lines.hpp).
// =====================================================================================

#include "core/db/text_lines.hpp"

#include <cstdio>
#include <string>
#include <vector>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace
{

std::string_view strip_cr_cai(std::string_view line)
{
  if (!line.empty() && line.back() == '\r')
    line.remove_suffix(1);
  return line;
}

bool stopped_cai(const std::atomic<bool>* stop)
{
  return stop && stop->load(std::memory_order_relaxed);
}

} // namespace

bool for_each_line_cai(std::string_view text, const line_fn& fn, const std::atomic<bool>* stop)
{
  std::size_t pos = 0;
  while (pos < text.size())
  {
    if (stopped_cai(stop))
      return false;
    std::size_t nl = text.find('\n', pos);
    if (nl == std::string_view::npos)
      nl = text.size();
    if (!fn(strip_cr_cai(text.substr(pos, nl - pos))))
      return false;
    pos = nl + 1;
  }
  return true;
}

bool for_each_file_line_cai(const std::filesystem::path& file, std::size_t block_size, const line_fn& fn, const std::atomic<bool>* stop)
{
#ifdef _WIN32
  FILE* f = _wfopen(file.c_str(), L"rb");
#else
  FILE* f = std::fopen(file.c_str(), "rb");
#endif
  if (!f)
  {
    LOG_WARN("database: cannot open \"{}\"", mx::util::to_utf8_cai(file));
    return false;
  }
  if (block_size < 64)
    block_size = 64;

  std::vector<char> block(block_size);
  std::string       carry;   // the start of a line that continues in the next block
  bool              ok = true;
  while (ok)
  {
    const std::size_t got = std::fread(block.data(), 1, block.size(), f);
    if (got == 0)
      break;
    std::string_view data(block.data(), got);
    std::size_t      pos = 0;
    if (!carry.empty())
    {
      const std::size_t nl = data.find('\n');
      if (nl == std::string_view::npos)
      {
        carry.append(data);
        continue;
      }
      carry.append(data.substr(0, nl));
      ok    = !stopped_cai(stop) && fn(strip_cr_cai(carry));
      pos   = nl + 1;
      carry.clear();
    }
    while (ok)
    {
      if (stopped_cai(stop))
      {
        ok = false;
        break;
      }
      const std::size_t nl = data.find('\n', pos);
      if (nl == std::string_view::npos)
      {
        carry.assign(data.substr(pos));
        break;
      }
      ok  = fn(strip_cr_cai(data.substr(pos, nl - pos)));
      pos = nl + 1;
    }
  }
  if (ok && !carry.empty())
    ok = !stopped_cai(stop) && fn(strip_cr_cai(carry));
  if (ok && std::ferror(f))
  {
    LOG_WARN("database: read error in \"{}\"", mx::util::to_utf8_cai(file));
    ok = false;
  }
  std::fclose(f);
  return ok;
}

void split_words_cai(std::string_view line, std::vector<std::string_view>& out)
{
  out.clear();
  std::size_t i = 0;
  while (i < line.size())
  {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
      ++i;
    const std::size_t start = i;
    while (i < line.size() && line[i] != ' ' && line[i] != '\t')
      ++i;
    if (i > start)
      out.push_back(line.substr(start, i - start));
  }
}

} // namespace mx::db
