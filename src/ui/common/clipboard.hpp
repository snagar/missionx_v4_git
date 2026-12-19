#pragma once
// =====================================================================================
// ui/common/clipboard.hpp
// Developer: Snagar.Dev
//
// Role:
//   Copy text to the computer's clipboard, and paste from it (ported from Shared Cockpit).
//   Windows and macOS: Dear ImGui's own clipboard code. Linux: Dear ImGui has none, so the
//   text goes to the first clipboard tool found: wl-copy (Wayland), else xclip or xsel (X11).
// =====================================================================================

#include <string>

namespace mx::ui
{

// True when this computer can copy (Linux: a clipboard tool was found).
bool can_copy_cai();
// Copies `text`; false when it could not.
bool copy_cai(const std::string& text);
// What to install when copying is not available ("wl-copy or xclip"), empty when it is.
std::string copy_needs_cai();
// The clipboard's text ("" when empty or not available).
std::string paste_cai();
// Linux: points the current ImGui context's Ctrl+C / Ctrl+V at the system clipboard
// (call once per window, right after its context is made). Elsewhere ImGui does it already.
void install_clipboard_cai();
// build 40: use the ImGui backend's clipboard everywhere (the test app: GLFW handles Wayland
// and X11 itself). Call before install_clipboard_cai(), which then does nothing.
void use_backend_clipboard_cai(bool use);

} // namespace mx::ui
