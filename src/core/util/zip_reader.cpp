// =====================================================================================
// core/util/zip_reader.cpp
// Developer: Snagar.Dev
//
// Role:
//   Zip reading on top of zlib (see zip_reader.hpp).
//
// Format (PKWARE APPNOTE), little endian:
//   end of central directory  0x06054b50: ... u16 entries, u32 cd size, u32 cd offset, u16 comment len
//   central directory entry   0x02014b50: ... u16 flags, u16 method, ..., u32 crc, u32 packed, u32 size,
//                             u16 name len, u16 extra len, u16 comment len, ..., u32 local offset, name
//   local header              0x04034b50: 30 bytes + name + extra, then the data
// =====================================================================================

#include "core/util/zip_reader.hpp"

#include <fstream>
#include <iterator>

#include <fmt/format.h>
#include <zlib.h>

#include "core/util/utf8_path.hpp"

namespace mx::util
{

namespace
{

constexpr std::uint32_t k_sig_eocd    = 0x06054b50;
constexpr std::uint32_t k_sig_central = 0x02014b50;
constexpr std::uint32_t k_sig_local   = 0x04034b50;
constexpr std::size_t   k_eocd_size   = 22;
constexpr std::size_t   k_max_comment = 0xFFFF;

std::uint16_t u16_at(const std::string& d, std::size_t p)
{
  return static_cast<std::uint16_t>(static_cast<unsigned char>(d[p]) | (static_cast<unsigned char>(d[p + 1]) << 8));
}

std::uint32_t u32_at(const std::string& d, std::size_t p)
{
  return static_cast<std::uint32_t>(u16_at(d, p)) | (static_cast<std::uint32_t>(u16_at(d, p + 2)) << 16);
}

} // namespace

bool safe_zip_path_cai(const std::string& name)
{
  if (name.empty() || name.front() == '/' || name.find('\\') != std::string::npos)
    return false;
  if (name.size() >= 2 && name[1] == ':')
    return false;   // a drive letter
  std::size_t start = 0;
  while (start <= name.size())
  {
    std::size_t end = name.find('/', start);
    if (end == std::string::npos)
      end = name.size();
    if (name.compare(start, end - start, "..") == 0 && end - start == 2)
      return false;
    start = end + 1;
  }
  return true;
}

bool zip_file::open_cai(const std::filesystem::path& file, std::string& error)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
  {
    error = "cannot open " + to_utf8_cai(file);
    return false;
  }
  return open_bytes_cai(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()), error);
}

bool zip_file::open_bytes_cai(std::string bytes, std::string& error)
{
  m_data = std::move(bytes);
  m_entries.clear();
  return read_index_cai(error);
}

bool zip_file::read_index_cai(std::string& error)
{
  const std::string& d = m_data;
  if (d.size() < k_eocd_size)
  {
    error = "not a zip file (too short)";
    return false;
  }
  // step 1: the end record, searched backwards (a comment may follow it)
  std::size_t eocd  = std::string::npos;
  const std::size_t lowest = d.size() > k_eocd_size + k_max_comment ? d.size() - k_eocd_size - k_max_comment : 0;
  for (std::size_t p = d.size() - k_eocd_size + 1; p-- > lowest;)
  {
    if (u32_at(d, p) == k_sig_eocd)
    {
      eocd = p;
      break;
    }
  }
  if (eocd == std::string::npos)
  {
    error = "not a zip file (no end record)";
    return false;
  }
  const std::uint16_t count     = u16_at(d, eocd + 10);
  const std::uint32_t cd_size   = u32_at(d, eocd + 12);
  const std::uint32_t cd_offset = u32_at(d, eocd + 16);
  if (count == 0xFFFF || cd_offset == 0xFFFFFFFFu || cd_size == 0xFFFFFFFFu)
  {
    error = "zip64 archives are not supported (keep the pack under 4 GB)";
    return false;
  }
  if (static_cast<std::size_t>(cd_offset) + cd_size > d.size())
  {
    error = "damaged zip (central directory outside the file)";
    return false;
  }
  // step 2: the entries
  std::size_t p = cd_offset;
  for (std::uint16_t i = 0; i < count; ++i)
  {
    if (p + 46 > d.size() || u32_at(d, p) != k_sig_central)
    {
      error = fmt::format("damaged zip (entry {} of {})", i + 1, count);
      return false;
    }
    zip_entry e;
    e.flags        = u16_at(d, p + 8);
    e.method       = u16_at(d, p + 10);
    e.crc32        = u32_at(d, p + 16);
    e.packed_size  = u32_at(d, p + 20);
    e.size         = u32_at(d, p + 24);
    const auto n   = u16_at(d, p + 28);
    const auto x   = u16_at(d, p + 30);
    const auto c   = u16_at(d, p + 32);
    e.local_offset = u32_at(d, p + 42);
    if (p + 46 + n > d.size())
    {
      error = "damaged zip (entry name)";
      return false;
    }
    e.name = d.substr(p + 46, n);
    m_entries.push_back(std::move(e));
    p += 46u + n + x + c;
  }
  return true;
}

bool zip_file::read_entry_cai(const zip_entry& e, std::string& out, std::string& error) const
{
  out.clear();
  const std::string& d = m_data;
  if (e.flags & 0x0001)
  {
    error = e.name + ": encrypted entries are not supported";
    return false;
  }
  if (e.method != 0 && e.method != 8)
  {
    error = fmt::format("{}: compression method {} is not supported (use Deflate)", e.name, e.method);
    return false;
  }
  const std::size_t h = e.local_offset;
  if (h + 30 > d.size() || u32_at(d, h) != k_sig_local)
  {
    error = e.name + ": damaged zip (local header)";
    return false;
  }
  const std::size_t data_at = h + 30 + u16_at(d, h + 26) + u16_at(d, h + 28);
  if (data_at + e.packed_size > d.size())
  {
    error = e.name + ": damaged zip (data outside the file)";
    return false;
  }
  if (e.method == 0)
    out.assign(d, data_at, e.packed_size);
  else
  {
    out.resize(e.size);
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)   // raw deflate (no zlib header in a zip)
    {
      error = e.name + ": zlib could not start";
      return false;
    }
    zs.next_in   = reinterpret_cast<Bytef*>(const_cast<char*>(d.data() + data_at));
    zs.avail_in  = e.packed_size;
    zs.next_out  = reinterpret_cast<Bytef*>(out.data());
    zs.avail_out = e.size;
    const int rc = e.size == 0 ? Z_STREAM_END : inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    if (rc != Z_STREAM_END || (e.size != 0 && zs.total_out != e.size))
    {
      error = e.name + ": damaged compressed data";
      out.clear();
      return false;
    }
  }
  const auto crc = static_cast<std::uint32_t>(crc32(0L, reinterpret_cast<const Bytef*>(out.data()), static_cast<uInt>(out.size())));
  if (crc != e.crc32)
  {
    error = e.name + ": checksum does not match (damaged zip)";
    out.clear();
    return false;
  }
  return true;
}

} // namespace mx::util
