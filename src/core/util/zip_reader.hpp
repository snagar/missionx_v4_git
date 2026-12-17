#pragma once
// =====================================================================================
// core/util/zip_reader.hpp
// Developer: Snagar.Dev
//
// Role:
//   A small zip reader (build 33), used to unpack the shipped random pack. Our own code on
//   top of zlib (already linked through curl on Windows, macOS and Linux), so no zip
//   library to keep up to date.
//
//   Supported: "stored" (0) and "deflate" (8) entries, what Windows, macOS, zip and 7-Zip
//   write by default. Not supported (a clear error, nothing written): other methods
//   (Deflate64, bzip2, LZMA), zip64 (archives over 4 GB), encrypted entries.
//   Names are UTF-8 ('/' separated). Each file's CRC-32 is checked.
//
// Functions:
//   read_zip_index_cai()   - the entries (from the central directory at the end)
//   read_zip_entry_cai()   - one entry's bytes, unpacked and checked
//   safe_zip_path_cai()    - false for names that would leave the target folder
//                            ("..", absolute, drive letters, '\')
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mx::util
{

struct zip_entry
{
  std::string   name;              // as stored, UTF-8, '/' separated
  std::uint16_t method{ 0 };       // 0 stored, 8 deflate
  std::uint16_t flags{ 0 };
  std::uint32_t crc32{ 0 };
  std::uint32_t packed_size{ 0 };
  std::uint32_t size{ 0 };
  std::uint32_t local_offset{ 0 };
  [[nodiscard]] bool is_dir() const { return !name.empty() && name.back() == '/'; }
};

class zip_file
{
public:
  // Reads the whole archive into memory (the random pack: a few MB) and its index.
  bool open_cai(const std::filesystem::path& file, std::string& error);
  // For tests: an archive already in memory.
  bool open_bytes_cai(std::string bytes, std::string& error);

  [[nodiscard]] const std::vector<zip_entry>& entries_cai() const { return m_entries; }
  bool read_entry_cai(const zip_entry& e, std::string& out, std::string& error) const;

private:
  bool read_index_cai(std::string& error);
  std::string            m_data;
  std::vector<zip_entry> m_entries;
};

bool safe_zip_path_cai(const std::string& name);

} // namespace mx::util
