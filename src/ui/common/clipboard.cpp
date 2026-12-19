// =====================================================================================
// ui/common/clipboard.cpp
// Developer: Snagar.Dev
//
// Role:
//   Clipboard copy / paste (see clipboard.hpp). Ported from Shared Cockpit.
// =====================================================================================

#include "ui/common/clipboard.hpp"

#include <imgui.h>

#include "core/log/log.hpp"

#if defined(__linux__)
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>
#endif

namespace mx::ui
{

namespace {

bool g_use_backend = false;   // build 40: the test app uses GLFW's clipboard

#if defined(__linux__)
// The clipboard tool's command lines (empty when none): looked for once.
struct tool_data
{
    std::string copy;
    std::string paste;
};
const tool_data& linux_tools_cai()
{
    static const tool_data tool = [] {
        auto lmbda_found = [](const char* name) {
            const char* path = std::getenv("PATH");
            if (!path)
                return false;
            std::string_view rest(path);
            while (!rest.empty()) {
                const std::size_t colon = rest.find(':');
                const std::string dir(rest.substr(0, colon));
                std::error_code ec;
                if (!dir.empty() && std::filesystem::exists(std::filesystem::path(dir) / name, ec))
                    return true;
                if (colon == std::string_view::npos)
                    break;
                rest.remove_prefix(colon + 1);
            }
            return false;
        };
        tool_data found;
        // timeout: a clipboard owner that never answers must not hang X-Plane.
        if (std::getenv("WAYLAND_DISPLAY") && lmbda_found("wl-copy"))
            found = {"wl-copy", lmbda_found("wl-paste") ? "timeout 1 wl-paste --no-newline" : ""};
        else if (lmbda_found("xclip"))
            found = {"xclip -selection clipboard", "timeout 1 xclip -selection clipboard -o"};
        else if (lmbda_found("xsel"))
            found = {"xsel --clipboard --input", "timeout 1 xsel --clipboard --output"};
        LOG_INFO("clipboard: {}", found.copy.empty() ? std::string("no tool found (wl-copy, xclip or xsel)")
                                                     : found.copy + (found.paste.empty() ? ", no paste" : ", paste: " + found.paste));
        return found;
    }();
    return tool;
}

// ImGui's hooks: Ctrl+C / Ctrl+V in text fields.
const char* get_text_cai(ImGuiContext*)
{
    static std::string text;                        // ImGui copies it at once
    text = paste_cai();
    return text.c_str();
}
void set_text_cai(ImGuiContext*, const char* text)
{
    copy_cai(text ? std::string(text) : std::string());
}
#endif

} // namespace

// True when this computer can copy.
bool can_copy_cai()
{
    if (g_use_backend)
        return true;
#if defined(__linux__)
    return !linux_tools_cai().copy.empty();
#else
    return true;
#endif
}

// What to install when copying is not available.
std::string copy_needs_cai()
{
    return can_copy_cai() ? std::string() : std::string("wl-copy or xclip");
}

// Copies `text`.
bool copy_cai(const std::string& text)
{
    if (g_use_backend)
    {
        ImGui::SetClipboardText(text.c_str());
        return true;
    }
#if defined(__linux__)
    const std::string& tool = linux_tools_cai().copy;
    if (tool.empty())
        return false;
    FILE* pipe = popen(tool.c_str(), "w");          // the tool keeps serving the text after we close
    if (!pipe)
        return false;
    const bool written = std::fwrite(text.data(), 1, text.size(), pipe) == text.size();
    const int status = pclose(pipe);
    if (!written || status != 0)
        LOG_WARN("clipboard: '{}' failed (status {})", tool, status);
    return written && status == 0;
#else
    ImGui::SetClipboardText(text.c_str());
    return true;
#endif
}

// The clipboard's text.
std::string paste_cai()
{
    if (g_use_backend)
    {
        const char* text = ImGui::GetClipboardText();
        return text ? std::string(text) : std::string();
    }
#if defined(__linux__)
    const std::string& tool = linux_tools_cai().paste;
    if (tool.empty())
        return {};
    FILE* pipe = popen((tool + " 2>/dev/null").c_str(), "r");
    if (!pipe)
        return {};
    std::string text;
    char buffer[1024];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0 && text.size() < 64 * 1024)
        text.append(buffer, n);
    pclose(pipe);                                   // empty clipboard: an error status, no text
    return text;
#else
    const char* text = ImGui::GetClipboardText();
    return text ? std::string(text) : std::string();
#endif
}

// Linux: the current context's clipboard hooks to the system clipboard.
void use_backend_clipboard_cai(bool use)
{
    g_use_backend = use;
}

void install_clipboard_cai()
{
    if (g_use_backend)
        return;
#if defined(__linux__)
    if (!ImGui::GetCurrentContext() || !can_copy_cai())
        return;
    ImGuiPlatformIO& io = ImGui::GetPlatformIO();
    io.Platform_GetClipboardTextFn = &get_text_cai;
    io.Platform_SetClipboardTextFn = &set_text_cai;
#endif
}

} // namespace mx::ui
