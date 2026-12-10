// =====================================================================================
// core/sim/xplane/xplane_datarefs.cpp
// Developer: Snagar.Dev
//
// Role:
//   XPLMDataAccess calls behind dataref_backend_cai (see xplane_datarefs.hpp).
// =====================================================================================

#include "core/sim/xplane/xplane_datarefs.hpp"

#include <XPLMDataAccess.h>

namespace mx::sim
{
namespace
{
XPLMDataRef ref_cai(void* h)
{
  return static_cast<XPLMDataRef>(h);
}
} // namespace

void* xplane_datarefs_cai::find_cai(const std::string& name) const { return XPLMFindDataRef(name.c_str()); }
int   xplane_datarefs_cai::types_cai(void* h) const { return static_cast<int>(XPLMGetDataRefTypes(ref_cai(h))); }
bool  xplane_datarefs_cai::writable_cai(void* h) const { return XPLMCanWriteDataRef(ref_cai(h)) != 0; }

int    xplane_datarefs_cai::get_int_cai(void* h) const { return XPLMGetDatai(ref_cai(h)); }
float  xplane_datarefs_cai::get_float_cai(void* h) const { return XPLMGetDataf(ref_cai(h)); }
double xplane_datarefs_cai::get_double_cai(void* h) const { return XPLMGetDatad(ref_cai(h)); }
void   xplane_datarefs_cai::set_int_cai(void* h, int v) const { XPLMSetDatai(ref_cai(h), v); }
void   xplane_datarefs_cai::set_float_cai(void* h, float v) const { XPLMSetDataf(ref_cai(h), v); }
void   xplane_datarefs_cai::set_double_cai(void* h, double v) const { XPLMSetDatad(ref_cai(h), v); }

int xplane_datarefs_cai::get_ints_cai(void* h, int* out, int offset, int count) const { return XPLMGetDatavi(ref_cai(h), out, offset, count); }
int xplane_datarefs_cai::get_floats_cai(void* h, float* out, int offset, int count) const { return XPLMGetDatavf(ref_cai(h), out, offset, count); }
int xplane_datarefs_cai::get_bytes_cai(void* h, void* out, int offset, int count) const { return XPLMGetDatab(ref_cai(h), out, offset, count); }
void xplane_datarefs_cai::set_ints_cai(void* h, const int* in, int offset, int count) const
{
  XPLMSetDatavi(ref_cai(h), const_cast<int*>(in), offset, count);
}
void xplane_datarefs_cai::set_floats_cai(void* h, const float* in, int offset, int count) const
{
  XPLMSetDatavf(ref_cai(h), const_cast<float*>(in), offset, count);
}
void xplane_datarefs_cai::set_bytes_cai(void* h, const void* in, int offset, int count) const
{
  XPLMSetDatab(ref_cai(h), const_cast<void*>(in), offset, count);
}

} // namespace mx::sim
