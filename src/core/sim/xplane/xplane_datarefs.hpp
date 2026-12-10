#pragma once
// =====================================================================================
// core/sim/xplane/xplane_datarefs.hpp
// Developer: Snagar.Dev
//
// Role:
//   The dataref backend for X-Plane: each call goes straight to the XPLMDataAccess
//   function of the same kind. Plugin target only; main thread only.
// =====================================================================================

#include "core/sim/dataref.hpp"

namespace mx::sim
{

// xplane_datarefs_cai
// Role: X-Plane's datarefs (see the file comment).
class xplane_datarefs_cai : public dataref_backend_cai
{
public:
  void* find_cai(const std::string& name) const override;
  int   types_cai(void* h) const override;
  bool  writable_cai(void* h) const override;

  int    get_int_cai(void* h) const override;
  float  get_float_cai(void* h) const override;
  double get_double_cai(void* h) const override;
  void   set_int_cai(void* h, int v) const override;
  void   set_float_cai(void* h, float v) const override;
  void   set_double_cai(void* h, double v) const override;

  int  get_ints_cai(void* h, int* out, int offset, int count) const override;
  int  get_floats_cai(void* h, float* out, int offset, int count) const override;
  int  get_bytes_cai(void* h, void* out, int offset, int count) const override;
  void set_ints_cai(void* h, const int* in, int offset, int count) const override;
  void set_floats_cai(void* h, const float* in, int offset, int count) const override;
  void set_bytes_cai(void* h, const void* in, int offset, int count) const override;
};

} // namespace mx::sim
