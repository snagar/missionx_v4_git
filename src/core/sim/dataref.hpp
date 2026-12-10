#pragma once
// =====================================================================================
// core/sim/dataref.hpp
// Developer: Snagar.Dev
//
// Role:
//   A safe way to read and write X-Plane datarefs. It replaces v3's dataref_param:
//   no raw arrays, no "new", no flags spread over the class; every value goes through
//   std::vector<double> (numbers) or std::string (byte data).
//
// Main types:
//   dataref_types        - the type bits of a dataref (same values as XPLMDataTypeID).
//   dataref_backend_cai  - what reads and writes the values: X-Plane (xplane_datarefs)
//                          or plain memory (fake_datarefs, for tests and the test app).
//   dataref_name         - "sim/a/b", "sim/a/b[3]" (one element) or "sim/a/b[2:4]"
//                          (4 elements from element 2). v3 wrote "[3]" too.
//   dataref_cai          - one dataref by name: finds it when first used (and again
//                          after refresh_cai(), e.g. a new plane), reads and writes
//                          numbers, arrays or text, and knows its type and array size.
//   dataref<T>           - the typed wrapper: T = int, float, double, bool,
//                          std::vector<float>, std::vector<int>, std::string.
//   dataref_registry_cai - one dataref_cai per name, shared by everyone; refresh_all_cai()
//                          after a plane change.
//   dataref_ramp_cai     - moves a dataref from its value now to a target over some
//                          seconds (v3's "interpolation"), arrays too.
//
// Thread rule:
//   Datarefs are main thread only (X-Plane). The registry remembers the thread that made
//   it; a call from another thread is refused and logged.
//
// Flow (read):
//   dataref_cai::numbers_cai() -> find (once) -> backend get by type -> vector<double>
//   (an element range "[2:4]" reads only those elements)
// =====================================================================================

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace mx::sim
{

// The type bits (same values as XPLMDataTypeID).
namespace dataref_types
{
inline constexpr int k_int         = 1;
inline constexpr int k_float       = 2;
inline constexpr int k_double      = 4;
inline constexpr int k_float_array = 8;
inline constexpr int k_int_array   = 16;
inline constexpr int k_data        = 32;
} // namespace dataref_types

// dataref_backend_cai
// Role: reads and writes values; one handle per dataref (nullptr = not found).
class dataref_backend_cai
{
public:
  virtual ~dataref_backend_cai() = default;

  virtual void* find_cai(const std::string& name) const = 0;
  virtual int   types_cai(void* handle) const           = 0;
  virtual bool  writable_cai(void* handle) const        = 0;

  virtual int    get_int_cai(void* h) const = 0;
  virtual float  get_float_cai(void* h) const = 0;
  virtual double get_double_cai(void* h) const = 0;
  virtual void   set_int_cai(void* h, int v) const = 0;
  virtual void   set_float_cai(void* h, float v) const = 0;
  virtual void   set_double_cai(void* h, double v) const = 0;

  // Arrays: "out" == nullptr returns the array size.
  virtual int  get_ints_cai(void* h, int* out, int offset, int count) const = 0;
  virtual int  get_floats_cai(void* h, float* out, int offset, int count) const = 0;
  virtual int  get_bytes_cai(void* h, void* out, int offset, int count) const = 0;
  virtual void set_ints_cai(void* h, const int* in, int offset, int count) const = 0;
  virtual void set_floats_cai(void* h, const float* in, int offset, int count) const = 0;
  virtual void set_bytes_cai(void* h, const void* in, int offset, int count) const = 0;
};

// dataref_name
// Role: a parsed dataref name.
struct dataref_name
{
  std::string base;         // "sim/a/b"
  int         offset{ 0 };  // first element (arrays)
  int         count{ -1 };  // -1 = all elements from "offset"; "[3]" gives count 1
  bool        ok{ false };  // false: the brackets were not understood
};

// "sim/a/b[2:4]" -> { "sim/a/b", 2, 4, true }.
dataref_name parse_dataref_name_cai(const std::string& text);

// dataref_cai
// Role: one dataref by name (see the file comment).
class dataref_cai
{
public:
  dataref_cai(const dataref_backend_cai& backend, std::string name);

  const std::string& name_cai() const { return m_text; }

  // Finds the dataref when not found yet. True when it is there.
  bool find_cai();

  // Forgets the handle (it is found again on the next use).
  void refresh_cai() { m_handle = nullptr; m_tried = false; }

  bool is_found_cai() { return find_cai(); }
  bool is_writable_cai();
  bool is_array_cai();
  bool is_text_cai();
  int  types_cai();

  // The array size (0 for a single value).
  int array_size_cai();

  // The value(s) as numbers. Single values give one number. Empty when not found.
  std::vector<double> numbers_cai();

  // The first number (or "fallback" when not found or empty).
  double number_cai(double fallback = 0.0);

  // Byte data as text (stops at the first 0 byte).
  std::string text_cai();

  // Writes numbers: one number to a single value, or to the array elements in the range
  // (one number is written to every element of the range). False when not found or read-only.
  bool set_numbers_cai(const std::vector<double>& values);
  bool set_number_cai(double v) { return set_numbers_cai({ v }); }
  bool set_text_cai(const std::string& text);

  // "123.5" or "1,2,3" or the text - for the log and the UI.
  std::string to_text_cai();

private:
  // The element range for arrays: [first, first + n) clipped to the array size.
  void range_cai(int size, int& first, int& n) const;

  const dataref_backend_cai& m_backend;
  std::string                m_text;   // as written ("sim/a/b[2]")
  dataref_name               m_name;
  void*                      m_handle{ nullptr };
  bool                       m_tried{ false };
};

// dataref<T>
// Role: a typed view of a dataref_cai.
template <class T>
class dataref
{
public:
  explicit dataref(dataref_cai& ref) : m_ref(ref) {}

  T get_cai() const
  {
    if constexpr (std::is_same_v<T, std::string>)
      return m_ref.text_cai();
    else if constexpr (std::is_same_v<T, std::vector<float>> || std::is_same_v<T, std::vector<int>> || std::is_same_v<T, std::vector<double>>)
    {
      T out;
      for (double d : m_ref.numbers_cai())
        out.push_back(static_cast<typename T::value_type>(d));
      return out;
    }
    else if constexpr (std::is_same_v<T, bool>)
      return m_ref.number_cai() != 0.0;
    else
      return static_cast<T>(m_ref.number_cai());
  }

  bool set_cai(const T& v) const
  {
    if constexpr (std::is_same_v<T, std::string>)
      return m_ref.set_text_cai(v);
    else if constexpr (std::is_same_v<T, std::vector<float>> || std::is_same_v<T, std::vector<int>> || std::is_same_v<T, std::vector<double>>)
      return m_ref.set_numbers_cai(std::vector<double>(v.begin(), v.end()));
    else if constexpr (std::is_same_v<T, bool>)
      return m_ref.set_number_cai(v ? 1.0 : 0.0);
    else
      return m_ref.set_number_cai(static_cast<double>(v));
  }

  dataref_cai& raw_cai() const { return m_ref; }

private:
  dataref_cai& m_ref;
};

// dataref_registry_cai
// Role: one dataref_cai per name; main thread only.
class dataref_registry_cai
{
public:
  explicit dataref_registry_cai(const dataref_backend_cai& backend);

  // The dataref for "name" (made on first use). nullptr when called from another thread.
  dataref_cai* get_cai(const std::string& name);

  // A typed view. Throws std::logic_error from another thread (a programming error).
  template <class T>
  dataref<T> typed_cai(const std::string& name)
  {
    auto* r = get_cai(name);
    if (r == nullptr)
      throw_wrong_thread_cai();
    return dataref<T>(*r);
  }

  // Finds every dataref again (after a plane change).
  void refresh_all_cai();

  std::size_t size_cai() const { return m_refs.size(); }

private:
  [[noreturn]] static void throw_wrong_thread_cai();

  const dataref_backend_cai&                           m_backend;
  std::thread::id                                      m_thread;
  std::map<std::string, std::unique_ptr<dataref_cai>> m_refs;
};

// dataref_ramp_cai
// Role: moves a dataref to a target over some seconds, in steps (see the file comment).
class dataref_ramp_cai
{
public:
  // "target": one number (for every element) or one per element. "seconds" <= 0 = at once.
  dataref_ramp_cai(dataref_cai& ref, std::vector<double> target, double seconds);

  // Moves one step; "now_sec" is any clock in seconds. True when done.
  bool update_cai(double now_sec);

  bool is_done_cai() const { return m_done; }

  // For checkpoints: how far it got (0..1).
  double progress_cai() const { return m_progress; }

private:
  dataref_cai&        m_ref;
  std::vector<double> m_start;
  std::vector<double> m_target;
  double              m_seconds{ 0.0 };
  std::optional<double> m_start_time;
  double              m_progress{ 0.0 };
  bool                m_done{ false };
};

} // namespace mx::sim
