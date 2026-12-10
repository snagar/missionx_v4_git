# =====================================================================================
# cmake/build_time.cmake
# Developer: Snagar.Dev
#
# Role:
#   Writes <OUTPUT> with the current time, on every build, so the UI shows when the
#   running plugin was built. Only core/info.cpp includes it, so one small file is
#   compiled again each time.
#
# Run with:  cmake -DOUTPUT=<file> -P build_time.cmake
# =====================================================================================

string(TIMESTAMP _now "%Y-%m-%d %H:%M")
set(_text "#pragma once\n// Generated on every build by cmake/build_time.cmake. Do not edit.\n#define MX_BUILD_TIME \"${_now}\"\n")
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" _old)
    if(_old STREQUAL _text)
        return()
    endif()
endif()
file(WRITE "${OUTPUT}" "${_text}")
