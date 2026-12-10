#pragma once
// =====================================================================================
// core/sim/fake/fake_datarefs.hpp
// Developer: Snagar.Dev
//
// Role:
//   A dataref backend in plain memory, for the tests and the test app. Datarefs are
//   added with add_*_cai() and then behave like X-Plane's (types, read-only, arrays).
// =====================================================================================

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "core/sim/dataref.hpp"

namespace mx::sim
{

// fake_datarefs_cai
// Role: datarefs in memory (see the file comment).
class fake_datarefs_cai : public dataref_backend_cai
{
public:
  struct entry
  {
    int                 types{ 0 };
    bool                writable{ true };
    std::vector<double> values;   // one value, or the array
    std::string         bytes;
  };

  void add_number_cai(const std::string& name, int types, double v, bool writable = true)
  {
    m_entries[name] = entry{ types, writable, { v }, {} };
  }
  void add_array_cai(const std::string& name, int types, std::vector<double> v, bool writable = true)
  {
    m_entries[name] = entry{ types, writable, std::move(v), {} };
  }
  void add_text_cai(const std::string& name, std::string text, bool writable = true)
  {
    m_entries[name] = entry{ dataref_types::k_data, writable, {}, std::move(text) };
  }
  entry* entry_cai(const std::string& name)
  {
    auto it = m_entries.find(name);
    return it == m_entries.end() ? nullptr : &it->second;
  }

  void* find_cai(const std::string& name) const override
  {
    auto it = m_entries.find(name);
    return it == m_entries.end() ? nullptr : const_cast<entry*>(&it->second);
  }
  int  types_cai(void* h) const override { return e(h).types; }
  bool writable_cai(void* h) const override { return e(h).writable; }

  int    get_int_cai(void* h) const override { return static_cast<int>(std::lround(first(h))); }
  float  get_float_cai(void* h) const override { return static_cast<float>(first(h)); }
  double get_double_cai(void* h) const override { return first(h); }
  void   set_int_cai(void* h, int v) const override { set_first(h, v); }
  void   set_float_cai(void* h, float v) const override { set_first(h, v); }
  void   set_double_cai(void* h, double v) const override { set_first(h, v); }

  int get_ints_cai(void* h, int* out, int offset, int count) const override { return get_array(h, out, offset, count); }
  int get_floats_cai(void* h, float* out, int offset, int count) const override { return get_array(h, out, offset, count); }
  int get_bytes_cai(void* h, void* out, int offset, int count) const override
  {
    const auto& b = e(h).bytes;
    if (out == nullptr)
      return static_cast<int>(b.size());
    const int n = std::max(0, std::min(count, static_cast<int>(b.size()) - offset));
    std::copy_n(b.begin() + offset, n, static_cast<char*>(out));
    return n;
  }
  void set_ints_cai(void* h, const int* in, int offset, int count) const override { set_array(h, in, offset, count); }
  void set_floats_cai(void* h, const float* in, int offset, int count) const override { set_array(h, in, offset, count); }
  void set_bytes_cai(void* h, const void* in, int offset, int count) const override
  {
    auto& b = e(h).bytes;
    if (static_cast<int>(b.size()) < offset + count)
      b.resize(static_cast<std::size_t>(offset + count));
    std::copy_n(static_cast<const char*>(in), count, b.begin() + offset);
  }

private:
  static entry& e(void* h) { return *static_cast<entry*>(h); }
  static double first(void* h) { return e(h).values.empty() ? 0.0 : e(h).values.front(); }
  static void   set_first(void* h, double v)
  {
    if (e(h).values.empty())
      e(h).values.push_back(v);
    else
      e(h).values.front() = v;
  }
  template <class T>
  static int get_array(void* h, T* out, int offset, int count)
  {
    const auto& v = e(h).values;
    if (out == nullptr)
      return static_cast<int>(v.size());
    const int n = std::max(0, std::min(count, static_cast<int>(v.size()) - offset));
    for (int i = 0; i < n; ++i)
      out[i] = static_cast<T>(v[static_cast<std::size_t>(offset + i)]);
    return n;
  }
  template <class T>
  static void set_array(void* h, const T* in, int offset, int count)
  {
    auto& v = e(h).values;
    for (int i = 0; i < count && offset + i < static_cast<int>(v.size()); ++i)
      v[static_cast<std::size_t>(offset + i)] = static_cast<double>(in[i]);
  }

  std::map<std::string, entry> m_entries;
};

} // namespace mx::sim
