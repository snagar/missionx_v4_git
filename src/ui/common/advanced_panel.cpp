// =====================================================================================
// src/ui/common/advanced_panel.cpp
// Developer: Snagar.Dev
//
// Role: see advanced_panel.hpp (build 110; the tabs came from the Flight plan page, build 109).
// =====================================================================================

#include "ui/common/advanced_panel.hpp"

#include <algorithm>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/flightplan/simbrief.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace fp = mx::flightplan;

namespace
{

// 111 fix1: designed for the smallest plugin window first: the cards are one line (icon and
// title; their words in the tooltip and under the cards for the chosen one)
constexpr float k_adv_choice_h_em  = 1.9f;   // a choice card's height (x the font size)
constexpr float k_weight_field_em  = 6.0f;
constexpr float k_three_columns_em = 27.0f;  // wider than this: the cards in three columns (else two)
constexpr int   k_max_crew        = 20;

struct time_card
{
  fp::time_choice choice;
  const char*     icon;
  const char*     title;
  const char*     words;
};
constexpr time_card k_time_cards[] = {
  { fp::time_choice::xplane, ICON_FA_PLANE, "X-Plane's own", "The date and time stay as they are" },
  { fp::time_choice::plan_departure, ICON_FA_PLANE_DEPARTURE, "The plan's departure", "The departure time (Zulu), as in the plan" },
  { fp::time_choice::computer, ICON_FA_DESKTOP, "The computer's", "Today, now, as your computer's clock" },
  { fp::time_choice::any_time, ICON_FA_RANDOM, "Any time", "A random day, in your parts of the day" },
  { fp::time_choice::exact, ICON_FA_CALENDAR_ALT, "An exact time", "The day and the time you choose" },
  { fp::time_choice::preferred, ICON_FA_CALENDAR_CHECK, "Preferred months", "A random day in your months and parts of the day" },
};
constexpr const char* k_month_short[]  = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
constexpr int         k_month_length[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
// 111: the parts of the day: toggles, several can be on (none: any hour)
constexpr const char* k_part_names[] = { "Morning", "Afternoon", "Evening", "Night" };
constexpr const char* k_part_hours[] = { "06:00 to 12:00", "12:00 to 17:00", "17:00 to 21:00", "21:00 to 06:00" };

bool ui_day_parts_cai(fp::advanced_options& options)
{
  bool        changed  = false;
  const auto& style    = ImGui::GetStyle();
  ImGui::TextColored(theme::k_text_dim, "%s", "Parts of the day (none chosen: any hour)");
  const float button_w = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x * 3.0f) / 4.0f;
  for (int part = 0; part < fp::k_day_part_count; ++part)
  {
    if (part > 0)
      ImGui::SameLine();
    const auto bit   = fp::day_part_bit_cai(static_cast<fp::day_part>(part));
    const bool on    = (options.parts & bit) != 0;
    const auto label = fmt::format("{}##adv_part{}", k_part_names[part], part);
    if (ui_color_button_cai(label.c_str(), ImVec2(button_w, 0.0f), on ? theme::k_button : theme::k_button_off))
    {
      options.parts = static_cast<std::uint8_t>(options.parts ^ bit);
      changed       = true;
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(k_part_hours[part]);
  }
  return changed;
}

// "85", "85 kg" or "187 lb": the value in kg; the other unit shown after the box
bool ui_weight_field_cai(const char* id, std::string& text, double& kg)
{
  if (text.empty())
    text = fmt::format("{:.0f}", kg);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * k_weight_field_em);
  ImGui::InputText(id, &text);
  const bool done = ImGui::IsItemDeactivatedAfterEdit();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("A weight in kg, or in lb (\"187 lb\")");
  bool changed = false;
  if (done)
  {
    if (const auto parsed = fp::parse_weight_kg_cai(text))
    {
      kg      = *parsed;
      changed = true;
    }
    text = fmt::format("{:.0f}", kg);   // shown in kg again (a bad value: the old one)
  }
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "kg (%.0f lb)", kg * fp::k_lb_per_kg);
  return changed;
}

bool ui_time_tab_cai(fp::advanced_options& options, const fp::flight_plan* plan)
{
  bool        changed = false;
  const float font    = ImGui::GetFontSize();
  const auto& style   = ImGui::GetStyle();
  const float avail   = ImGui::GetContentRegionAvail().x;
  const int   columns = avail > font * k_three_columns_em ? 3 : 2;
  const float card_w  = (avail - style.ItemSpacing.x * static_cast<float>(columns - 1)) / static_cast<float>(columns);
  const float card_h  = font * k_adv_choice_h_em;
  ImDrawList* draw    = ImGui::GetWindowDrawList();
  const auto& pal     = theme::palette_cai();
  int         index   = 0;
  const char* chosen_words = nullptr;
  for (const auto& card : k_time_cards)
  {
    if (index % columns != 0)
      ImGui::SameLine();
    // Generate has no flight plan: "The plan's departure" is greyed out
    const bool   usable = plan != nullptr || card.choice != fp::time_choice::plan_departure;
    const bool   chosen = options.time == card.choice && usable;
    const ImVec2 at     = ImGui::GetCursorScreenPos();
    ImGui::PushID(index);
    ImGui::BeginDisabled(!usable);
    if (ImGui::InvisibleButton("##adv_card", ImVec2(card_w, card_h)))
    {
      options.time = card.choice;
      changed      = true;
    }
    ImGui::EndDisabled();
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::PopID();
    const ImVec2 end(at.x + card_w, at.y + card_h);
    draw->AddRectFilled(at, end, ImGui::GetColorU32(chosen ? theme::k_button : (hovered && usable) ? pal.end_card_line : pal.end_card_bg), font * 0.4f);
    draw->AddRect(at, end, ImGui::GetColorU32(chosen ? theme::k_button : pal.end_card_line), font * 0.4f);
    const ImU32 ink    = ImGui::GetColorU32(chosen ? theme::k_text_on_color : usable ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : theme::k_text_dim);
    const float text_y = at.y + (card_h - font) * 0.5f;
    draw->AddText(ImGui::GetFont(), font, ImVec2(at.x + font * 0.45f, text_y), ink, card.icon);
    draw->AddText(ImGui::GetFont(), font, ImVec2(at.x + font * 1.75f, text_y), ink, ui_fit_text_cai(card.title, card_w - font * 2.1f).c_str());
    if (hovered)
      ui_tooltip_cai(usable ? fmt::format("{}: {}", card.title, card.words).c_str() : "Only for a mission built from a flight plan (its departure time)");
    if (chosen)
      chosen_words = card.words;
    ++index;
  }
  // the chosen card's words (one line, cut at the end)
  if (chosen_words != nullptr)
  {
    ui_text_ellipsis_cai(chosen_words, ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  }

  // what the chosen card needs
  switch (options.time)
  {
    case fp::time_choice::xplane: break;   // the words above say it
    case fp::time_choice::plan_departure:
      if (plan == nullptr)
        ImGui::TextColored(theme::k_text_dim, "%s", "Only for a flight plan: X-Plane's own time is used.");
      else if (plan->departure_z.empty())
        ui_wrapped_text_cai(ICON_FA_EXCLAMATION_TRIANGLE " This plan has no departure time: X-Plane's own time is used. Set it on the Takeoff tab.", &theme::k_warn_text);
      else
        ImGui::Text("Departure: %s, set as Zulu time.", plan->departure_z.c_str());
      break;
    case fp::time_choice::computer: break;
    case fp::time_choice::any_time:
      changed |= ui_day_parts_cai(options);   // 111
      break;
    case fp::time_choice::exact:
    {
      // the day as a month and a day
      int month = 0;
      int day   = options.exact_day_of_year;
      while (month < 11 && day > k_month_length[month])
      {
        day -= k_month_length[month];
        ++month;
      }
      bool edited = false;
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Day");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(font * 4.0f);
      if (ImGui::BeginCombo("##adv_month", k_month_short[month]))
      {
        for (int each = 0; each < 12; ++each)
          if (ImGui::Selectable(k_month_short[each], each == month))
          {
            month  = each;
            edited = true;
          }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      ImGui::SetNextItemWidth(font * 5.0f);
      edited |= ImGui::InputInt("##adv_day", &day);
      ImGui::SameLine();
      ImGui::TextUnformatted("Time");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(font * 5.0f);
      edited |= ImGui::InputInt("##adv_hour", &options.exact_hour);
      ImGui::SameLine();
      ImGui::TextUnformatted(":");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(font * 5.0f);
      edited |= ImGui::InputInt("##adv_minute", &options.exact_minute, 5, 15);
      if (edited)
      {
        day             = std::clamp(day, 1, k_month_length[month]);
        int day_of_year = day;
        for (int each = 0; each < month; ++each)
          day_of_year += k_month_length[each];
        options.exact_day_of_year = day_of_year;
        options.exact_hour        = std::clamp(options.exact_hour, 0, 23);
        options.exact_minute      = std::clamp(options.exact_minute, 0, 59);
        changed                   = true;
      }
      ImGui::TextColored(theme::k_text_dim, "Local time at the start: %02d %s, %02d:%02d", day, k_month_short[month], options.exact_hour, options.exact_minute);
      break;
    }
    case fp::time_choice::preferred:
    {
      ImGui::TextColored(theme::k_text_dim, "%s", "Months (none chosen: any month)");
      // 111 fix1: one row of 12 when the names fit, else two rows of 6
      const float one_row_w = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x * 11.0f) / 12.0f;
      const int   per_row   = one_row_w >= ImGui::CalcTextSize("May").x + style.FramePadding.x * 2.0f ? 12 : 6;
      const float button_w  = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x * static_cast<float>(per_row - 1)) / static_cast<float>(per_row);
      for (int each = 0; each < 12; ++each)
      {
        if (each % per_row != 0)
          ImGui::SameLine();
        const bool on    = (options.months & (1u << each)) != 0;
        const auto label = fmt::format("{}##adv_m{}", k_month_short[each], each);
        if (ui_color_button_cai(label.c_str(), ImVec2(button_w, 0.0f), on ? theme::k_button : theme::k_button_off))
        {
          options.months = static_cast<std::uint16_t>(options.months ^ (1u << each));
          changed        = true;
        }
      }
      changed |= ui_day_parts_cai(options);   // 111
      break;
    }
  }
  if (options.time == fp::time_choice::any_time || options.time == fp::time_choice::preferred)
    ImGui::TextColored(theme::k_text_dim, "%s", plan != nullptr ? "The day and the hour are picked when you press Build." : "The day and the hour are picked when you press Generate.");
  return changed;
}

bool ui_weight_tab_cai(fp::advanced_options& options, const fp::flight_plan* plan, advanced_panel_state& state)
{
  bool changed = ImGui::Checkbox("Set the weight when the mission starts##adv_weight_on", &options.weight_on);
  ImGui::SameLine();
  ui_help_marker_cai("Off: the payload and the fuel stay as they are in X-Plane. On: the crew and the payload below are loaded, "
                     "and the fuel when you choose it.");
  ImGui::BeginDisabled(!options.weight_on);
  // the crew
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(ICON_FA_USER " Crew");
  ImGui::SameLine();
  // 112 fix2: one step per click; holding the button does not repeat (InputInt's buttons did)
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 2.2f);
  if (ImGui::InputInt("##adv_crew", &options.crew, 0, 0))
  {
    options.crew = std::clamp(options.crew, 0, k_max_crew);
    changed      = true;
  }
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
  if (ImGui::Button("-##adv_crew_less", ImVec2(ImGui::GetFrameHeight(), 0.0f)) && options.crew > 0)
  {
    --options.crew;
    changed = true;
  }
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
  if (ImGui::Button("+##adv_crew_more", ImVec2(ImGui::GetFrameHeight(), 0.0f)) && options.crew < k_max_crew)
  {
    ++options.crew;
    changed = true;
  }
  ImGui::SameLine();
  ImGui::TextUnformatted("each");
  ImGui::SameLine();
  changed |= ui_weight_field_cai("##adv_crew_kg", state.crew_kg_text, options.crew_kg);

  // the payload: SimBrief's, or your own (the crew is added)
  const fp::flight_plan none;
  const fp::flight_plan& source           = plan != nullptr ? *plan : none;
  const auto             simbrief_payload = fp::simbrief_kg_cai(source, fp::k_sb_payload);
  const auto             simbrief_fuel    = fp::simbrief_kg_cai(source, fp::k_sb_block_fuel);
  const char*            no_simbrief      = plan != nullptr ? "(no SimBrief plan)" : "(flight plan only)";
  // 112 fix2: each on one line: "Payload: [ ] SimBrief ... [x] Yours [100] kg" (the smallest window)
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", "Payload:");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("The crew is added to it");
  ImGui::SameLine();
  bool use_simbrief = false;
  if (plan != nullptr)   // 112 fix2: Generate has no flight plan: no SimBrief choice (room in the smallest window)
  {
    ImGui::BeginDisabled(!simbrief_payload);
    use_simbrief = options.simbrief_payload && simbrief_payload.has_value();
    if (ImGui::Checkbox("SimBrief payload##adv_sb_payload", &use_simbrief))
    {
      options.simbrief_payload = use_simbrief;
      changed                  = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s", simbrief_payload ? fp::weight_text_cai(*simbrief_payload).c_str() : no_simbrief);
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(use_simbrief);
  changed |= ImGui::Checkbox("Yours##adv_own_payload", &options.own_payload);
  ImGui::SameLine();
  ImGui::BeginDisabled(!options.own_payload);
  changed |= ui_weight_field_cai("##adv_payload_kg", state.payload_text, options.payload_kg);
  ImGui::EndDisabled();
  ImGui::EndDisabled();

  // the fuel: SimBrief's block fuel, or your own (110)
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", "Fuel:");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Never more than the plane holds");
  ImGui::SameLine();
  bool use_fuel = false;
  if (plan != nullptr)   // 112 fix2: Generate has no flight plan: no SimBrief choice (room in the smallest window)
  {
    ImGui::BeginDisabled(!simbrief_fuel);
    use_fuel = options.simbrief_fuel && simbrief_fuel.has_value();
    if (ImGui::Checkbox("SimBrief fuel (block)##adv_sb_fuel", &use_fuel))
    {
      options.simbrief_fuel = use_fuel;
      changed               = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s", simbrief_fuel ? fp::weight_text_cai(*simbrief_fuel).c_str() : no_simbrief);
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(use_fuel);
  changed |= ImGui::Checkbox("Yours##adv_own_fuel", &options.own_fuel);
  ImGui::SameLine();
  ImGui::BeginDisabled(!options.own_fuel);
  changed |= ui_weight_field_cai("##adv_fuel_kg", state.fuel_text, options.fuel_kg);
  ImGui::EndDisabled();
  ImGui::EndDisabled();

  // what will be loaded (one line)
  {
    std::string loads;
    if (const auto payload = fp::start_payload_kg_cai(options, source))
      loads = "Payload " + fp::weight_text_cai(*payload);
    if (const auto fuel = fp::start_fuel_kg_cai(options, source))
      loads += (loads.empty() ? "" : "  \xC2\xB7  ") + std::string("Fuel ") + fp::weight_text_cai(*fuel);
    if (!loads.empty())
      ui_text_ellipsis_cai(ICON_FA_ARROW_RIGHT " To load: " + loads, ImGui::GetContentRegionAvail().x);
  }
  ImGui::EndDisabled();
  return changed;
}

void ui_weather_tab_cai()
{
  int chosen = 0;
  ImGui::RadioButton("X-Plane's own (as it is)##adv_wx_xp", &chosen, 0);
  ImGui::BeginDisabled();
  ImGui::RadioButton("The plan's METARs (a later build)##adv_wx_metar", &chosen, 1);
  ImGui::RadioButton("A weather set saved with the mission (a later build)##adv_wx_set", &chosen, 2);
  ImGui::EndDisabled();
  ImGui::TextColored(theme::k_text_dim, "%s", "The weather is not changed when the mission starts.");
}

} // namespace

bool ui_advanced_tabs_cai(const char* id, fp::advanced_options& options, const fp::flight_plan* plan, advanced_panel_state& state)
{
  bool changed = false;
  ImGui::PushID(id);
  if (ImGui::BeginTabBar("##adv_tabs"))   // 111 fix1: no line above (all off by default: the summary says it)
  {
    const auto lmbda_flags = [&state](int tab) { return state.tab_pick == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None; };
    if (ImGui::BeginTabItem(ICON_FA_CLOCK " Date and time##adv_time", nullptr, lmbda_flags(0)))
    {
      changed |= ui_time_tab_cai(options, plan);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(ICON_FA_WEIGHT_HANGING " Weight##adv_weight", nullptr, lmbda_flags(1)))
    {
      changed |= ui_weight_tab_cai(options, plan, state);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(ICON_FA_CLOUD_SUN " Weather##adv_weather", nullptr, lmbda_flags(2)))
    {
      ui_weather_tab_cai();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    state.tab_pick = -1;
  }
  ImGui::PopID();
  return changed;
}

} // namespace mx::ui
