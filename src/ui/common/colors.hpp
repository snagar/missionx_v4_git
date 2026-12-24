#pragma once
// =====================================================================================
// ui/common/colors.hpp
// Developer: Snagar.Dev
//
// Role:
//   Named colors (build 41), ported from v3's mx_colors.hpp: a name reads better than
//   numbers. The CSS names, v3's own mx_ colors, and v4's map colors (mx_map_..., mx_...).
//
// Usage:
//   ImGui::TextColored(color::darkorange, "...");
//   dl->AddLine(a, b, color::u32_cai(color::mx_chart_blue));          // draw lists want packed colors
//   dl->AddRectFilled(a, b, color::u32_cai(color::white, 0.8f));       // with its own alpha
//
// Notes:
//   - v3's "color_vec4_" prefix is gone: the namespace says what they are.
//   - v3's flcDebugColors (a color that fades over time) is not ported (not used yet).
// =====================================================================================

#include <imgui.h>

namespace mx::ui::color
{

// clang-format off
inline constexpr ImVec4 aliceblue             { 0.941f, 0.973f, 1.000f, 1.0f };
inline constexpr ImVec4 antiquewhite          { 0.980f, 0.922f, 0.843f, 1.0f };
inline constexpr ImVec4 aqua                  { 0.000f, 1.000f, 1.000f, 1.0f };
inline constexpr ImVec4 aquamarine            { 0.498f, 1.000f, 0.831f, 1.0f };
inline constexpr ImVec4 azure                 { 0.941f, 1.000f, 1.000f, 1.0f };
inline constexpr ImVec4 beige                 { 0.961f, 0.961f, 0.863f, 1.0f };
inline constexpr ImVec4 bisque                { 1.000f, 0.894f, 0.769f, 1.0f };
inline constexpr ImVec4 black                 { 0.000f, 0.000f, 0.000f, 1.0f };
inline constexpr ImVec4 blanchedalmond        { 1.000f, 0.922f, 0.804f, 1.0f };
inline constexpr ImVec4 blue                  { 0.000f, 0.000f, 1.000f, 1.0f };
inline constexpr ImVec4 blueviolet            { 0.541f, 0.169f, 0.886f, 1.0f };
inline constexpr ImVec4 brown                 { 0.647f, 0.165f, 0.165f, 1.0f };
inline constexpr ImVec4 burlywood             { 0.871f, 0.722f, 0.529f, 1.0f };
inline constexpr ImVec4 cadetblue             { 0.373f, 0.620f, 0.627f, 1.0f };
inline constexpr ImVec4 chartreuse            { 0.498f, 1.000f, 0.000f, 1.0f };
inline constexpr ImVec4 chocolate             { 0.824f, 0.412f, 0.118f, 1.0f };
inline constexpr ImVec4 coral                 { 1.000f, 0.498f, 0.314f, 1.0f };
inline constexpr ImVec4 cornflowerblue        { 0.392f, 0.584f, 0.929f, 1.0f };
inline constexpr ImVec4 cornsilk              { 1.000f, 0.973f, 0.863f, 1.0f };
inline constexpr ImVec4 crimson               { 0.863f, 0.078f, 0.235f, 1.0f };
inline constexpr ImVec4 cyan                  { 0.000f, 1.000f, 1.000f, 1.0f };
inline constexpr ImVec4 darkblue              { 0.000f, 0.000f, 0.545f, 1.0f };
inline constexpr ImVec4 darkcyan              { 0.000f, 0.545f, 0.545f, 1.0f };
inline constexpr ImVec4 darkgoldenrod         { 0.722f, 0.525f, 0.043f, 1.0f };
inline constexpr ImVec4 darkgray              { 0.663f, 0.663f, 0.663f, 1.0f };
inline constexpr ImVec4 darkgreen             { 0.000f, 0.392f, 0.000f, 1.0f };
inline constexpr ImVec4 darkgrey              { 0.663f, 0.663f, 0.663f, 1.0f };
inline constexpr ImVec4 darkkhaki             { 0.741f, 0.718f, 0.420f, 1.0f };
inline constexpr ImVec4 darkmagenta           { 0.545f, 0.000f, 0.545f, 1.0f };
inline constexpr ImVec4 darkolivegreen        { 0.333f, 0.420f, 0.184f, 1.0f };
inline constexpr ImVec4 darkorange            { 1.000f, 0.549f, 0.000f, 1.0f };
inline constexpr ImVec4 darkorchid            { 0.600f, 0.196f, 0.800f, 1.0f };
inline constexpr ImVec4 darkred               { 0.545f, 0.000f, 0.000f, 1.0f };
inline constexpr ImVec4 darksalmon            { 0.914f, 0.588f, 0.478f, 1.0f };
inline constexpr ImVec4 darkseagreen          { 0.561f, 0.737f, 0.561f, 1.0f };
inline constexpr ImVec4 darkslateblue         { 0.282f, 0.239f, 0.545f, 1.0f };
inline constexpr ImVec4 darkslategray         { 0.184f, 0.310f, 0.310f, 1.0f };
inline constexpr ImVec4 darkslategrey         { 0.184f, 0.310f, 0.310f, 1.0f };
inline constexpr ImVec4 darkturquoise         { 0.000f, 0.808f, 0.820f, 1.0f };
inline constexpr ImVec4 darkviolet            { 0.580f, 0.000f, 0.827f, 1.0f };
inline constexpr ImVec4 deeppink              { 1.000f, 0.078f, 0.576f, 1.0f };
inline constexpr ImVec4 deepskyblue           { 0.000f, 0.749f, 1.000f, 1.0f };
inline constexpr ImVec4 dimgray               { 0.412f, 0.412f, 0.412f, 1.0f };
inline constexpr ImVec4 dimgrey               { 0.412f, 0.412f, 0.412f, 1.0f };
inline constexpr ImVec4 dodgerblue            { 0.118f, 0.565f, 1.000f, 1.0f };
inline constexpr ImVec4 firebrick             { 0.698f, 0.133f, 0.133f, 1.0f };
inline constexpr ImVec4 floralwhite           { 1.000f, 0.980f, 0.941f, 1.0f };
inline constexpr ImVec4 forestgreen           { 0.133f, 0.545f, 0.133f, 1.0f };
inline constexpr ImVec4 fuchsia               { 1.000f, 0.000f, 1.000f, 1.0f };
inline constexpr ImVec4 gainsboro             { 0.863f, 0.863f, 0.863f, 1.0f };
inline constexpr ImVec4 ghostwhite            { 0.973f, 0.973f, 1.000f, 1.0f };
inline constexpr ImVec4 gold                  { 1.000f, 0.843f, 0.000f, 1.0f };
inline constexpr ImVec4 goldenrod             { 0.855f, 0.647f, 0.125f, 1.0f };
inline constexpr ImVec4 gray                  { 0.502f, 0.502f, 0.502f, 1.0f };
inline constexpr ImVec4 green                 { 0.000f, 0.502f, 0.000f, 1.0f };
inline constexpr ImVec4 greenyellow           { 0.678f, 1.000f, 0.184f, 1.0f };
inline constexpr ImVec4 grey                  { 0.502f, 0.502f, 0.502f, 1.0f };
inline constexpr ImVec4 honeydew              { 0.941f, 1.000f, 0.941f, 1.0f };
inline constexpr ImVec4 hotpink               { 1.000f, 0.412f, 0.706f, 1.0f };
inline constexpr ImVec4 indianred             { 0.804f, 0.361f, 0.361f, 1.0f };
inline constexpr ImVec4 indigo                { 0.294f, 0.000f, 0.510f, 1.0f };
inline constexpr ImVec4 ivory                 { 1.000f, 1.000f, 0.941f, 1.0f };
inline constexpr ImVec4 khaki                 { 0.941f, 0.902f, 0.549f, 1.0f };
inline constexpr ImVec4 lavender              { 0.902f, 0.902f, 0.980f, 1.0f };
inline constexpr ImVec4 lavenderblush         { 1.000f, 0.941f, 0.961f, 1.0f };
inline constexpr ImVec4 lawngreen             { 0.486f, 0.988f, 0.000f, 1.0f };
inline constexpr ImVec4 lemonchiffon          { 1.000f, 0.980f, 0.804f, 1.0f };
inline constexpr ImVec4 lightblue             { 0.678f, 0.847f, 0.902f, 1.0f };
inline constexpr ImVec4 lightcoral            { 0.941f, 0.502f, 0.502f, 1.0f };
inline constexpr ImVec4 lightcyan             { 0.878f, 1.000f, 1.000f, 1.0f };
inline constexpr ImVec4 lightgoldenrodyellow  { 0.980f, 0.980f, 0.824f, 1.0f };
inline constexpr ImVec4 lightgray             { 0.827f, 0.827f, 0.827f, 1.0f };
inline constexpr ImVec4 lightgreen            { 0.565f, 0.933f, 0.565f, 1.0f };
inline constexpr ImVec4 lightgrey             { 0.827f, 0.827f, 0.827f, 1.0f };
inline constexpr ImVec4 lightpink             { 1.000f, 0.714f, 0.757f, 1.0f };
inline constexpr ImVec4 lightsalmon           { 1.000f, 0.627f, 0.478f, 1.0f };
inline constexpr ImVec4 lightseagreen         { 0.125f, 0.698f, 0.667f, 1.0f };
inline constexpr ImVec4 lightskyblue          { 0.529f, 0.808f, 0.980f, 1.0f };
inline constexpr ImVec4 lightslategray        { 0.467f, 0.533f, 0.600f, 1.0f };
inline constexpr ImVec4 lightslategrey        { 0.467f, 0.533f, 0.600f, 1.0f };
inline constexpr ImVec4 lightsteelblue        { 0.690f, 0.769f, 0.871f, 1.0f };
inline constexpr ImVec4 lightyellow           { 1.000f, 1.000f, 0.878f, 1.0f };
inline constexpr ImVec4 lime                  { 0.000f, 1.000f, 0.000f, 1.0f };
inline constexpr ImVec4 limegreen             { 0.196f, 0.804f, 0.196f, 1.0f };
inline constexpr ImVec4 linen                 { 0.980f, 0.941f, 0.902f, 1.0f };
inline constexpr ImVec4 magenta               { 1.000f, 0.000f, 1.000f, 1.0f };
inline constexpr ImVec4 maroon                { 0.502f, 0.000f, 0.000f, 1.0f };
inline constexpr ImVec4 mediumaquamarine      { 0.400f, 0.804f, 0.667f, 1.0f };
inline constexpr ImVec4 mediumblue            { 0.000f, 0.000f, 0.804f, 1.0f };
inline constexpr ImVec4 mediumorchid          { 0.729f, 0.333f, 0.827f, 1.0f };
inline constexpr ImVec4 mediumpurple          { 0.576f, 0.439f, 0.859f, 1.0f };
inline constexpr ImVec4 mediumseagreen        { 0.235f, 0.702f, 0.443f, 1.0f };
inline constexpr ImVec4 mediumslateblue       { 0.482f, 0.408f, 0.933f, 1.0f };
inline constexpr ImVec4 mediumspringgreen     { 0.000f, 0.980f, 0.604f, 1.0f };
inline constexpr ImVec4 mediumturquoise       { 0.282f, 0.820f, 0.800f, 1.0f };
inline constexpr ImVec4 mediumvioletred       { 0.780f, 0.082f, 0.522f, 1.0f };
inline constexpr ImVec4 midnightblue          { 0.098f, 0.098f, 0.439f, 1.0f };
inline constexpr ImVec4 mintcream             { 0.961f, 1.000f, 0.980f, 1.0f };
inline constexpr ImVec4 mistyrose             { 1.000f, 0.894f, 0.882f, 1.0f };
inline constexpr ImVec4 moccasin              { 1.000f, 0.894f, 0.710f, 1.0f };
inline constexpr ImVec4 navajowhite           { 1.000f, 0.871f, 0.678f, 1.0f };
inline constexpr ImVec4 navy                  { 0.000f, 0.000f, 0.502f, 1.0f };
inline constexpr ImVec4 oldlace               { 0.992f, 0.961f, 0.902f, 1.0f };
inline constexpr ImVec4 olive                 { 0.502f, 0.502f, 0.000f, 1.0f };
inline constexpr ImVec4 olivedrab             { 0.420f, 0.557f, 0.137f, 1.0f };
inline constexpr ImVec4 orange                { 1.000f, 0.647f, 0.000f, 1.0f };
inline constexpr ImVec4 orangered             { 1.000f, 0.271f, 0.000f, 1.0f };
inline constexpr ImVec4 orchid                { 0.855f, 0.439f, 0.839f, 1.0f };
inline constexpr ImVec4 palegoldenrod         { 0.933f, 0.910f, 0.667f, 1.0f };
inline constexpr ImVec4 palegreen             { 0.596f, 0.984f, 0.596f, 1.0f };
inline constexpr ImVec4 paleturquoise         { 0.686f, 0.933f, 0.933f, 1.0f };
inline constexpr ImVec4 palevioletred         { 0.859f, 0.439f, 0.576f, 1.0f };
inline constexpr ImVec4 papayawhip            { 1.000f, 0.937f, 0.835f, 1.0f };
inline constexpr ImVec4 peachpuff             { 1.000f, 0.855f, 0.725f, 1.0f };
inline constexpr ImVec4 peru                  { 0.804f, 0.522f, 0.247f, 1.0f };
inline constexpr ImVec4 pink                  { 1.000f, 0.753f, 0.796f, 1.0f };
inline constexpr ImVec4 plum                  { 0.867f, 0.627f, 0.867f, 1.0f };
inline constexpr ImVec4 powderblue            { 0.690f, 0.878f, 0.902f, 1.0f };
inline constexpr ImVec4 purple                { 0.502f, 0.000f, 0.502f, 1.0f };
inline constexpr ImVec4 red                   { 1.000f, 0.000f, 0.000f, 1.0f };
inline constexpr ImVec4 rosybrown             { 0.737f, 0.561f, 0.561f, 1.0f };
inline constexpr ImVec4 royalblue             { 0.255f, 0.412f, 0.882f, 1.0f };
inline constexpr ImVec4 saddlebrown           { 0.545f, 0.271f, 0.075f, 1.0f };
inline constexpr ImVec4 salmon                { 0.980f, 0.502f, 0.447f, 1.0f };
inline constexpr ImVec4 sandybrown            { 0.957f, 0.643f, 0.376f, 1.0f };
inline constexpr ImVec4 seagreen              { 0.180f, 0.545f, 0.341f, 1.0f };
inline constexpr ImVec4 seashell              { 1.000f, 0.961f, 0.933f, 1.0f };
inline constexpr ImVec4 sienna                { 0.627f, 0.322f, 0.176f, 1.0f };
inline constexpr ImVec4 silver                { 0.753f, 0.753f, 0.753f, 1.0f };
inline constexpr ImVec4 skyblue               { 0.529f, 0.808f, 0.922f, 1.0f };
inline constexpr ImVec4 slateblue             { 0.416f, 0.353f, 0.804f, 1.0f };
inline constexpr ImVec4 slategray             { 0.439f, 0.502f, 0.565f, 1.0f };
inline constexpr ImVec4 slategrey             { 0.439f, 0.502f, 0.565f, 1.0f };
inline constexpr ImVec4 snow                  { 1.000f, 0.980f, 0.980f, 1.0f };
inline constexpr ImVec4 springgreen           { 0.000f, 1.000f, 0.498f, 1.0f };
inline constexpr ImVec4 steelblue             { 0.275f, 0.510f, 0.706f, 1.0f };
inline constexpr ImVec4 tan                   { 0.824f, 0.706f, 0.549f, 1.0f };
inline constexpr ImVec4 teal                  { 0.000f, 0.502f, 0.502f, 1.0f };
inline constexpr ImVec4 thistle               { 0.847f, 0.749f, 0.847f, 1.0f };
inline constexpr ImVec4 tomato                { 1.000f, 0.388f, 0.278f, 1.0f };
inline constexpr ImVec4 turquoise             { 0.251f, 0.878f, 0.816f, 1.0f };
inline constexpr ImVec4 violet                { 0.933f, 0.510f, 0.933f, 1.0f };
inline constexpr ImVec4 wheat                 { 0.961f, 0.871f, 0.702f, 1.0f };
inline constexpr ImVec4 white                 { 1.000f, 1.000f, 1.000f, 1.0f };
inline constexpr ImVec4 whitesmoke            { 0.961f, 0.961f, 0.961f, 1.0f };
inline constexpr ImVec4 yellow                { 1.000f, 1.000f, 0.000f, 1.0f };
inline constexpr ImVec4 yellowgreen           { 0.604f, 0.804f, 0.196f, 1.0f };
inline constexpr ImVec4 mx_bluish             { 0.325f, 0.427f, 0.549f, 1.0f };   // rgb(83, 109, 140)
inline constexpr ImVec4 mx_dark_bluish        { 0.380f, 0.500f, 0.640f, 1.0f };   // rgb(38, 50, 64)
inline constexpr ImVec4 mx_redish             { 0.560f, 0.123f, 0.204f, 1.0f };   // rgb (143, 31, 52)
inline constexpr ImVec4 mx_dimgreenyellow     { 0.439f, 0.600f, 0.284f, 1.0f };
inline constexpr ImVec4 mx_dimgreen           { 0.239f, 0.412f, 0.084f, 1.0f };
inline constexpr ImVec4 mx_dimblack           { 0.112f, 0.112f, 0.112f, 1.0f };
inline constexpr ImVec4 mx_map_ocean          { 0.804f, 0.871f, 0.933f, 1.0f };   // the world map sea (205, 222, 238)
inline constexpr ImVec4 mx_map_coast          { 0.235f, 0.333f, 0.431f, 1.0f };   // coastlines (60, 85, 110)
inline constexpr ImVec4 mx_map_border         { 0.588f, 0.431f, 0.588f, 1.0f };   // country borders (150, 110, 150)
inline constexpr ImVec4 mx_map_lake           { 0.314f, 0.510f, 0.686f, 1.0f };   // lakes (80, 130, 175)
inline constexpr ImVec4 mx_map_grid           { 0.667f, 0.745f, 0.824f, 1.0f };   // lat / lon grid (170, 190, 210)
inline constexpr ImVec4 mx_map_text           { 0.118f, 0.157f, 0.235f, 1.0f };   // map text (30, 40, 60)
inline constexpr ImVec4 mx_copied_yellow      { 1.000f, 0.839f, 0.000f, 1.0f };   // "Copied", the found airport pulse (255, 214, 0)
inline constexpr ImVec4 mx_halo_dark          { 0.118f, 0.118f, 0.118f, 1.0f };   // dark box behind yellow text (30, 30, 30)
inline constexpr ImVec4 mx_task_star          { 0.471f, 0.784f, 1.000f, 1.0f };   // map: a task star (120, 200, 255)
inline constexpr ImVec4 mx_task_star_dim      { 0.588f, 0.667f, 0.784f, 1.0f };   // map: a task star, other leg (150, 170, 200)
inline constexpr ImVec4 mx_target_star        { 1.000f, 0.667f, 0.000f, 1.0f };   // map: the target star (255, 170, 0)
inline constexpr ImVec4 mx_target_star_dim    { 0.902f, 0.784f, 0.471f, 1.0f };   // map: the target star, other leg (230, 200, 120)
inline constexpr ImVec4 mx_start_plane        { 0.157f, 0.471f, 0.902f, 1.0f };   // map: the mission start plane (40, 120, 230)
inline constexpr ImVec4 mx_chart_blue         { 0.078f, 0.235f, 0.627f, 1.0f };   // airport with an ILS, chart blue (20, 60, 160)
inline constexpr ImVec4 mx_chart_magenta      { 0.667f, 0.118f, 0.549f, 1.0f };   // airport without an ILS, chart magenta (170, 30, 140)
inline constexpr ImVec4 mx_runway_hard        { 0.235f, 0.235f, 0.275f, 1.0f };   // asphalt / concrete runway (60, 60, 70)
inline constexpr ImVec4 mx_runway_soft        { 0.471f, 0.549f, 0.353f, 1.0f };   // grass / dirt / gravel runway (120, 140, 90)
inline constexpr ImVec4 mx_runway_water       { 0.157f, 0.431f, 0.784f, 1.0f };   // water runway (40, 110, 200)
inline constexpr ImVec4 mx_plane              { 1.000f, 0.353f, 0.122f, 1.0f };   // the user's plane on the map (255, 90, 31)
inline constexpr ImVec4 mx_plane_edge         { 0.157f, 0.078f, 0.039f, 1.0f };   // its outline (40, 20, 10)
inline constexpr ImVec4 mx_label_ink          { 0.078f, 0.078f, 0.157f, 1.0f };   // map label text (20, 20, 40)
inline constexpr ImVec4 mx_ramp_fits          { 0.078f, 0.471f, 0.784f, 1.0f };   // a ramp that suits the plane type (20, 120, 200)
inline constexpr ImVec4 mx_ramp_other         { 0.471f, 0.471f, 0.510f, 1.0f };   // a ramp that may not suit it (120, 120, 130)
inline constexpr ImVec4 mx_boundary           { 0.667f, 0.118f, 0.549f, 1.0f };   // airport boundary outline (170, 30, 140)
// build 51: procedures, chosen to stand out on the light map and away from the airport
// blue / magenta and the orange plane / target
inline constexpr ImVec4 mx_proc_sid           { 0.490f, 0.180f, 0.950f, 1.0f };   // departure (SID): violet (125, 46, 242)
inline constexpr ImVec4 mx_proc_star          { 0.000f, 0.600f, 0.700f, 1.0f };   // arrival (STAR): teal (0, 153, 179)
inline constexpr ImVec4 mx_proc_approach      { 0.000f, 0.680f, 0.250f, 1.0f };   // approach: green (0, 173, 64)
inline constexpr ImVec4 mx_proc_missed        { 0.900f, 0.100f, 0.120f, 1.0f };   // missed approach: red (230, 26, 31)
inline constexpr ImVec4 mx_proc_msa           { 0.550f, 0.330f, 0.060f, 1.0f };   // build 66: the MSA circle: brown (140, 84, 15)
inline constexpr ImVec4 mx_proc_ink           { 0.060f, 0.060f, 0.100f, 1.0f };   // procedure label text (15, 15, 25), on a white halo
// clang-format on

// A packed color for draw lists. alpha < 0 keeps the color's own alpha.
inline ImU32 u32_cai(const ImVec4& c, float alpha = -1.0f)
{
  return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, alpha < 0.0f ? c.w : alpha));
}

} // namespace mx::ui::color
