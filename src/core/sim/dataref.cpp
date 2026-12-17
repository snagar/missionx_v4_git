// =====================================================================================
// core/sim/dataref.cpp
// Developer: Snagar.Dev
//
// Role:
//   Datarefs by name, typed views, the registry and ramps (see dataref.hpp).
// =====================================================================================

#include "core/sim/dataref.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

#include <fmt/format.h>

#include "core/log/log.hpp"

namespace mx::sim
{
namespace
{

// "12" -> 12; false on anything else.
bool parse_int_cai(const std::string& text, int& out)
{
  if (text.empty())
    return false;
  const auto res = std::from_chars(text.data(), text.data() + text.size(), out);
  return res.ec == std::errc() && res.ptr == text.data() + text.size() && out >= 0;
}

// Whole numbers without ".0", others with up to 6 digits.
std::string number_text_cai(double v)
{
  if (std::fabs(v - std::round(v)) < 1e-9 && std::fabs(v) < 1e15)
    return fmt::format("{}", static_cast<long long>(std::llround(v)));
  return fmt::format("{:.6g}", v);
}

} // namespace


// ---- names -----------------------------------------------------------------------------

dataref_name parse_dataref_name_cai(const std::string& text)
{
  dataref_name out;
  const auto   open = text.find('[');
  if (open == std::string::npos)
  {
    out.base = text;
    out.ok   = !text.empty();
    return out;
  }
  out.base = text.substr(0, open);
  if (out.base.empty() || text.back() != ']')
    return out;
  const std::string inside = text.substr(open + 1, text.size() - open - 2);
  const auto        colon  = inside.find(':');
  if (colon == std::string::npos)
  {
    out.ok    = parse_int_cai(inside, out.offset);
    out.count = 1;
    return out;
  }
  out.ok = parse_int_cai(inside.substr(0, colon), out.offset) && parse_int_cai(inside.substr(colon + 1), out.count) && out.count > 0;
  return out;
}

// ---- dataref_cai -----------------------------------------------------------------------

dataref_cai::dataref_cai(const dataref_backend_cai& backend, std::string name)
  : m_backend(backend), m_text(std::move(name)), m_name(parse_dataref_name_cai(m_text))
{
  if (!m_name.ok)
    LOG_WARN("dataref: cannot read the name \"{}\" (expected sim/a/b, sim/a/b[3] or sim/a/b[2:4])", m_text);
}

bool dataref_cai::find_cai()
{
  if (m_handle != nullptr)
    return true;
  if (m_tried || !m_name.ok)
    return false;
  m_tried  = true;
  m_handle = m_backend.find_cai(m_name.base);
  if (m_handle == nullptr)
    LOG_DEBUG("dataref: not found: {}", m_name.base);
  return m_handle != nullptr;
}

int dataref_cai::types_cai()
{
  return find_cai() ? m_backend.types_cai(m_handle) : 0;
}

bool dataref_cai::is_writable_cai()
{
  return find_cai() && m_backend.writable_cai(m_handle);
}

bool dataref_cai::is_array_cai()
{
  const int t = types_cai();
  // a dataref can be both a single value and an array: the single value wins unless a range was asked for
  const bool single = (t & (dataref_types::k_int | dataref_types::k_float | dataref_types::k_double)) != 0;
  const bool array  = (t & (dataref_types::k_int_array | dataref_types::k_float_array)) != 0;
  return array && (!single || m_text.find('[') != std::string::npos);
}

bool dataref_cai::is_text_cai()
{
  const int t = types_cai();
  return (t & dataref_types::k_data) != 0 && (t & ~dataref_types::k_data) == 0;
}

int dataref_cai::array_size_cai()
{
  if (!is_array_cai())
    return 0;
  const int t = types_cai();
  return (t & dataref_types::k_float_array) != 0 ? m_backend.get_floats_cai(m_handle, nullptr, 0, 0)
                                                 : m_backend.get_ints_cai(m_handle, nullptr, 0, 0);
}

void dataref_cai::range_cai(int size, int& first, int& n) const
{
  first = std::min(m_name.offset, size);
  n     = m_name.count < 0 ? size - first : std::min(m_name.count, size - first);
}

std::vector<double> dataref_cai::numbers_cai()
{
  std::vector<double> out;
  if (!find_cai())
    return out;
  const int t = types_cai();

  if (is_array_cai())
  {
    int first = 0;
    int n     = 0;
    range_cai(array_size_cai(), first, n);
    if (n <= 0)
      return out;
    if ((t & dataref_types::k_float_array) != 0)
    {
      std::vector<float> buf(static_cast<std::size_t>(n));
      const int          got = m_backend.get_floats_cai(m_handle, buf.data(), first, n);
      out.assign(buf.begin(), buf.begin() + std::max(0, got));
    }
    else
    {
      std::vector<int> buf(static_cast<std::size_t>(n));
      const int        got = m_backend.get_ints_cai(m_handle, buf.data(), first, n);
      out.assign(buf.begin(), buf.begin() + std::max(0, got));
    }
    return out;
  }
  if ((t & dataref_types::k_double) != 0)
    out.push_back(m_backend.get_double_cai(m_handle));
  else if ((t & dataref_types::k_float) != 0)
    out.push_back(m_backend.get_float_cai(m_handle));
  else if ((t & dataref_types::k_int) != 0)
    out.push_back(m_backend.get_int_cai(m_handle));
  return out;
}

double dataref_cai::number_cai(double fallback)
{
  const auto v = numbers_cai();
  return v.empty() ? fallback : v.front();
}

std::string dataref_cai::text_cai()
{
  if (!find_cai() || (types_cai() & dataref_types::k_data) == 0)
    return {};
  const int size = m_backend.get_bytes_cai(m_handle, nullptr, 0, 0);
  if (size <= 0)
    return {};
  std::string buf(static_cast<std::size_t>(size), '\0');
  const int   got = m_backend.get_bytes_cai(m_handle, buf.data(), 0, size);
  buf.resize(static_cast<std::size_t>(std::max(0, got)));
  const auto zero = buf.find('\0');
  if (zero != std::string::npos)
    buf.resize(zero);
  return buf;
}

bool dataref_cai::set_numbers_cai(const std::vector<double>& values)
{
  if (values.empty() || !is_writable_cai())
    return false;
  const int t = types_cai();

  if (is_array_cai())
  {
    int first = 0;
    int n     = 0;
    range_cai(array_size_cai(), first, n);
    if (n <= 0)
      return false;
    // one value: every element of the range; more values: one each (missing ones keep the last)
    std::vector<double> v(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
      v[static_cast<std::size_t>(i)] = values[std::min(static_cast<std::size_t>(i), values.size() - 1)];
    if ((t & dataref_types::k_float_array) != 0)
    {
      std::vector<float> buf;
      buf.reserve(v.size());
      for (double d : v)
        buf.push_back(static_cast<float>(d));   // MSVC C4244 when built from the double range directly
      m_backend.set_floats_cai(m_handle, buf.data(), first, n);
    }
    else
    {
      std::vector<int> buf;
      for (double d : v)
        buf.push_back(static_cast<int>(std::lround(d)));
      m_backend.set_ints_cai(m_handle, buf.data(), first, n);
    }
    return true;
  }
  if ((t & dataref_types::k_double) != 0)
    m_backend.set_double_cai(m_handle, values.front());
  else if ((t & dataref_types::k_float) != 0)
    m_backend.set_float_cai(m_handle, static_cast<float>(values.front()));
  else if ((t & dataref_types::k_int) != 0)
    m_backend.set_int_cai(m_handle, static_cast<int>(std::lround(values.front())));
  else
    return false;
  return true;
}

bool dataref_cai::set_text_cai(const std::string& text)
{
  if (!is_writable_cai() || (types_cai() & dataref_types::k_data) == 0)
    return false;
  std::string buf = text;
  buf.push_back('\0');
  m_backend.set_bytes_cai(m_handle, buf.data(), 0, static_cast<int>(buf.size()));
  return true;
}

std::string dataref_cai::to_text_cai()
{
  if (!find_cai())
    return "(not found)";
  if (is_text_cai())
    return text_cai();
  std::string out;
  for (double d : numbers_cai())
    out += (out.empty() ? "" : ",") + number_text_cai(d);
  return out;
}

// ---- registry --------------------------------------------------------------------------

dataref_registry_cai::dataref_registry_cai(const dataref_backend_cai& backend) : m_backend(backend), m_thread(std::this_thread::get_id()) {}

dataref_cai* dataref_registry_cai::get_cai(const std::string& name)
{
  if (std::this_thread::get_id() != m_thread)
  {
    LOG_ERROR("dataref: \"{}\" was asked for from another thread (datarefs are main thread only)", name);
    return nullptr;
  }
  auto& slot = m_refs[name];
  if (!slot)
    slot = std::make_unique<dataref_cai>(m_backend, name);
  return slot.get();
}

void dataref_registry_cai::refresh_all_cai()
{
  for (auto& [name, ref] : m_refs)
    ref->refresh_cai();
}

void dataref_registry_cai::throw_wrong_thread_cai()
{
  throw std::logic_error("dataref used from a thread other than the main thread");
}

// ---- ramps -----------------------------------------------------------------------------

dataref_ramp_cai::dataref_ramp_cai(dataref_cai& ref, std::vector<double> target, double seconds)
  : m_ref(ref), m_target(std::move(target)), m_seconds(seconds)
{
}

bool dataref_ramp_cai::update_cai(double now_sec)
{
  if (m_done)
    return true;
  if (m_target.empty())
  {
    m_done = true;
    return true;
  }
  // step 1: the start values, on the first update
  if (!m_start_time)
  {
    m_start_time = now_sec;
    m_start      = m_ref.numbers_cai();
    if (m_start.empty())
    {
      LOG_WARN("dataref: ramp on \"{}\": not found, skipped", m_ref.name_cai());
      m_done = true;
      return true;
    }
  }

  // step 2: how far, then the values in between
  m_progress = m_seconds <= 0.0 ? 1.0 : std::clamp((now_sec - *m_start_time) / m_seconds, 0.0, 1.0);
  std::vector<double> now(m_start.size());
  for (std::size_t i = 0; i < m_start.size(); ++i)
  {
    const double target = m_target[std::min(i, m_target.size() - 1)];
    now[i]              = m_start[i] + (target - m_start[i]) * m_progress;
  }
  m_ref.set_numbers_cai(now);
  m_done = m_progress >= 1.0;
  return m_done;
}

} // namespace mx::sim
