#pragma once
// =====================================================================================
// ui/common/designer_access.hpp
// Developer: Snagar.Dev
//
// Role:
//   Access to the Designer screens, in About and on the closed Designer (build 100): who it
//   is open for (and Remove), or how to get a code (a donation; the proof to the e-mail
//   address), "Activate from the file" (designer.key) and the e-mail and code fields.
//
// Functions:
//   ui_designer_access_cai() - the section; saves the settings when the access changes.
// =====================================================================================

namespace mx::settings
{
struct settings_data;
}

namespace mx::ui
{

void ui_designer_access_cai(mx::settings::settings_data& settings);

} // namespace mx::ui
