#pragma once
// =====================================================================================
// src/core/flightplan/fms_export.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103: a flight plan as an X-Plane FMS file, format 1100
//   (developer.x-plane.com/article/flightplan-files-v11-fms-file-format/), for
//   <X-Plane>/Output/FMS plans/. ADEP / DEPRWY / SID / SIDTRANS, ADES / DESRWY / STAR /
//   STARTRANS, then NUMENR and one line per point: "type ident via altitude lat lon"
//   (1 airport, 2 NDB, 3 VOR, 11 fix, 28 map point). SID / STAR transition points are written by
//   their procedure, not as enroute lines. No APP: the approach is ATC's.
//
// Functions:
//   fms_text_cai()      - the file's text.
//   fms_file_name_cai() - "<plan name>.fms", or "<FROM><TO>.fms".
//   write_fms_cai()     - the text into a file.
// =====================================================================================

#include <filesystem>
#include <string>

#include "core/flightplan/flight_plan.hpp"
#include "core/flightplan/route_parser.hpp"

namespace mx::flightplan
{

inline constexpr const char* k_fms_folder = "Output/FMS plans";

std::string fms_text_cai(const flight_plan& plan, const parsed_route& route, const std::string& airac);
std::string fms_file_name_cai(const flight_plan& plan, const std::string& saved_name);
bool        write_fms_cai(const std::filesystem::path& file, const std::string& text, std::string& error);

} // namespace mx::flightplan
