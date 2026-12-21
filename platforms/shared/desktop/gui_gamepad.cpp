/*
 * Geardox - MS-DOS PC/AT Emulator
 * Copyright (C) 2026  Ignacio Sanchez

 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see http://www.gnu.org/licenses/
 *
 */

#define IMGUI_DEFINE_MATH_OPERATORS
#include <math.h>
#include "gui_gamepad.h"
#include "gui.h"
#include "gui_colors.h"
#include "gui_menus.h"
#include "gui_popups.h"
#include "emu_game.h"
#include "gamepad.h"

static bool toggle_layout = false;
static bool layout_focused = false;
static int player = 0;

static void draw_controller(int pad, const GDOX_Gamepad_State& state, float width);
static void draw_reset(int pad, bool centered);
static void draw_bindings(int pad, const GDOX_Gamepad_State& state, const Gamepad_Binding* bindings, bool layout);
static bool draw_binding(int pad, int input, const Gamepad_Binding& binding, bool down, bool layout);

void gui_toggle_gamepad_layout(void)
{
    toggle_layout = true;
}

bool gui_gamepad_layout_focused(void)
{
    return layout_focused && !gui_dialog_in_use;
}

static void center_item(float width)
{
    float space = ImGui::GetContentRegionAvail().x - width;
    if (space > 0)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + roundf(space * 0.5f));
}

static void center_text(const char* text)
{
    center_item(ImGui::CalcTextSize(text).x);
    ImGui::TextWrapped("%s", text);
}

static void center_block(float height, float content)
{
    if (height > content)
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + roundf((height - content) * 0.5f));
}

static const char* controller_name(int pad)
{
    SDL_Gamepad* controller = gamepad_controller[pad];
    const char* name = controller ? SDL_GetGamepadName(controller) : NULL;
    return name ? name : "No gamepad connected";
}

static void get_bindings(int pad, Gamepad_Binding* bindings)
{
    for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        gamepad_get_binding(pad, i, &bindings[i]);
}

static const char* mapping_status(int pad, const Gamepad_Binding* bindings)
{
    if (!emu_game_is_from_database())
    {
        GameDisk_Found found;
        if (emu_game_get_found(&found) && GameDescriptor::IsDescriptor(found.inner.empty() ?
            found.path.c_str() : found.inner.c_str()))
            return "Skipped for .gdox files";

        return "No database match";
    }

    const GDOX_Gamepad_Game* base = emu_game_get_base_gamepad(pad);
    if (!IsValidPointer(base))
        return "Off in Input settings";

    bool defined = base->mouse >= 0;
    for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
    {
        if ((bindings[i].mouse ? base->mouse : base->targets[i]) >= 0 &&
            bindings[i].source == Emu_Game_Source_Descriptor)
            return "Active";

        if (base->targets[i] >= 0)
            defined = true;
    }

    return defined ? "Overridden" : "No layout for this player";
}

static void header_divider(float width)
{
    float gap = ImGui::GetFontSize();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    pos.x += roundf((ImGui::GetContentRegionAvail().x - width) * 0.5f);
    pos.y += roundf(gap * 0.5f);
    ImGui::GetWindowDrawList()->AddLine(pos, pos + ImVec2(width, 0), ImGui::GetColorU32(ImGuiCol_Separator));
    ImGui::Dummy(ImVec2(0, gap));
}

static void draw_edit_controls(int pad)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    center_text("Click a row to edit it.");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    draw_reset(pad, true);
}

static void draw_mapping_info(int pad, const Gamepad_Binding* bindings, float block_width)
{
    const char* sources[] =
    {
        "Global settings", emu_game_is_from_database() ? "Game database" : ".gdox file", "Your changes"
    };
    int counts[IM_ARRAYSIZE(sources)] = { };
    for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        counts[bindings[i].source]++;

    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    center_text("Automatic mapping");
    ImGui::PopStyleColor();
    center_text(mapping_status(pad, bindings));
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Automatic mappings apply to games recognized by the database.\n"
            "A .gdox file uses its own mappings and inherits unspecified controls from global settings.");

    header_divider(block_width);
    float font = ImGui::GetFontSize();
    float swatch = roundf(font * 0.5f);
    float indent = swatch + ImGui::GetStyle().ItemInnerSpacing.x;
    float width = MIN(block_width, 11 * font);
    for (int i = 0; i < IM_ARRAYSIZE(sources); i++)
    {
        char count[8];
        snprintf(count, sizeof(count), "%d", counts[i]);
        center_item(width);
        float start = ImGui::GetCursorPosX();
        float number = start + width - ImGui::CalcTextSize(count).x;
        bool pushed = gui_push_game_source_color(i);
        ImVec2 pos = ImGui::GetCursorScreenPos() + ImVec2(0, roundf((font - swatch) * 0.5f));
        ImGui::GetWindowDrawList()->AddRectFilled(pos, pos + ImVec2(swatch, swatch),
            ImGui::GetColorU32(ImGuiCol_Text));
        ImGui::BeginGroup();
        ImGui::SetCursorPosX(start + indent);
        ImGui::PushTextWrapPos(number - ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::TextUnformatted(sources[i]);
        ImGui::PopTextWrapPos();
        ImGui::SameLine();
        ImGui::SetCursorPosX(number);
        ImGui::TextUnformatted(count);
        ImGui::EndGroup();
        if (pushed)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Number of rows using this source for Player %d.", pad + 1);
    }
}

void gui_gamepad_layout(void)
{
    layout_focused = false;
    bool open = true;
    if (toggle_layout)
    {
        toggle_layout = false;
        if (ImGui::IsPopupOpen("Gamepad Layout"))
            open = false;
        else
            ImGui::OpenPopup("Gamepad Layout");
    }

    if (!ImGui::IsPopupOpen("Gamepad Layout"))
        return;

    float font = ImGui::GetFontSize();
    ImVec2 space = ImGui::GetMainViewport()->WorkSize;
    float width = MIN(51 * font, space.x * 0.94f);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, space.y * 0.92f));
    gui_center_next_window();

    int flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::BeginPopupModal("Gamepad Layout", &open, flags))
        return;

    gui_in_use = true;
    bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsPopupOpen("Gamepad Key Configuration");
    const ImGuiStyle& style = ImGui::GetStyle();
    float available = ImGui::GetContentRegionAvail().x;
    bool wide = available >= 42 * font;
    bool game = emu_game_is_open();
    float diagram = MIN(available * 0.4f, 18 * font);
    float height = wide ? diagram * (230.0f / 360.0f) : 0.0f;
    GDOX_Gamepad_State state;
    Gamepad_Binding bindings[GDOX_GAMEPAD_INPUT_COUNT];
    bool show_bindings = false;

    const char* title = game ? emu_game_get_name() : "Global settings";
    ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextAlign, ImVec2(0.5f, 0.5f));
    ImGui::SeparatorText(title);
    ImGui::PopStyleVar();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) &&
        ImGui::CalcTextSize(title).x + 2 * style.SeparatorTextPadding.x > available)
        ImGui::SetTooltip("%s", title);

    if (ImGui::BeginTable("##gamepad_header", wide ? 3 : 1, ImGuiTableFlags_SizingStretchProp))
    {
        if (wide)
        {
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthFixed, diagram);
            ImGui::TableSetupColumn("Mapping", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        }

        ImGui::TableNextColumn();
        float block_width = MIN(ImGui::GetContentRegionAvail().x, 12 * font);
        float block_height = ImGui::GetFrameHeight() + 5 * ImGui::GetTextLineHeightWithSpacing();
        float player_height = ImGui::GetFrameHeight() + ImGui::GetTextLineHeightWithSpacing();
        center_block(height, game && gamepad_get_use(player) == GDOX_GAMEPAD_USE_KEYS ? block_height : player_height);
        float radios = 2 * (ImGui::GetFrameHeight() + style.ItemInnerSpacing.x) + style.ItemSpacing.x;
        center_item(radios + ImGui::CalcTextSize("Player 1").x + ImGui::CalcTextSize("Player 2").x);
        ImGui::RadioButton("Player 1", &player, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Player 2", &player, 1);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        center_text(controller_name(player));
        ImGui::PopStyleColor();

        gamepad_get_state(player, &state);
        show_bindings = gamepad_get_use(player) == GDOX_GAMEPAD_USE_KEYS;
        if (wide && game && show_bindings)
        {
            header_divider(block_width);
            draw_edit_controls(player);
        }

        ImGui::TableNextColumn();
        draw_controller(player, state, ImGui::GetContentRegionAvail().x);

        ImGui::TableNextColumn();
        float right = ImGui::GetContentRegionAvail().x;
        if (show_bindings)
        {
            get_bindings(player, bindings);
            if (game)
            {
                center_block(height, block_height);
                draw_mapping_info(player, bindings, MIN(right, block_width));
            }
            if (!game || !wide)
            {
                if (game)
                    ImGui::Spacing();
                center_block(height, ImGui::GetFrameHeight() + font + 2 * style.ItemSpacing.y);
                draw_edit_controls(player);
            }
        }
        else
        {
            char message[192];
            snprintf(message, sizeof(message), "Host Gamepad %d is set to %s. Select Keyboard and Mouse in Input > "
                "Host Gamepad %d > Use As to use key mappings.", player + 1, k_gamepad_uses[gamepad_get_use(player)].name,
                player + 1);
            center_block(height, ImGui::CalcTextSize(message, NULL, false, right).y);
            center_text(message);
        }

        ImGui::EndTable();
    }

    if (show_bindings)
    {
        ImGui::Spacing();
        draw_bindings(player, state, bindings, true);
    }

    layout_focused = ImGui::IsWindowFocused() && !ImGui::IsPopupOpen("Gamepad Key Configuration");
    if (layout_focused && escape)
    {
        layout_focused = false;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

static void draw_reset(int pad, bool centered)
{
    const char* label = "Reset to Defaults";
    if (centered)
        center_item(ImGui::CalcTextSize(label).x + 2 * ImGui::GetStyle().FramePadding.x);
    if (ImGui::Button(label))
        gamepad_reset_targets(pad);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Restore the active game's key assignments or the global defaults.");
}

void gui_gamepad_editor(int pad)
{
    GDOX_Gamepad_State state;
    gamepad_get_state(pad, &state);
    Gamepad_Binding bindings[GDOX_GAMEPAD_INPUT_COUNT];
    get_bindings(pad, bindings);
    draw_bindings(pad, state, bindings, false);
    ImGui::Separator();
    draw_reset(pad, false);
}

static void draw_bindings(int pad, const GDOX_Gamepad_State& state, const Gamepad_Binding* bindings, bool layout)
{
    static const int pairs[][2] =
    {
        { GDOX_GAMEPAD_INPUT_L2, GDOX_GAMEPAD_INPUT_R2 },
        { GDOX_GAMEPAD_INPUT_L1, GDOX_GAMEPAD_INPUT_R1 },
        { GDOX_GAMEPAD_INPUT_BACK, GDOX_GAMEPAD_INPUT_START },
        { GDOX_GAMEPAD_INPUT_DPAD_UP, GDOX_GAMEPAD_INPUT_Y },
        { GDOX_GAMEPAD_INPUT_DPAD_DOWN, GDOX_GAMEPAD_INPUT_A },
        { GDOX_GAMEPAD_INPUT_DPAD_LEFT, GDOX_GAMEPAD_INPUT_X },
        { GDOX_GAMEPAD_INPUT_DPAD_RIGHT, GDOX_GAMEPAD_INPUT_B },
        { GDOX_GAMEPAD_INPUT_L3, GDOX_GAMEPAD_INPUT_R3 },
        { GDOX_GAMEPAD_INPUT_LEFT_STICK_UP, GDOX_GAMEPAD_INPUT_RIGHT_STICK_UP },
        { GDOX_GAMEPAD_INPUT_LEFT_STICK_DOWN, GDOX_GAMEPAD_INPUT_RIGHT_STICK_DOWN },
        { GDOX_GAMEPAD_INPUT_LEFT_STICK_LEFT, GDOX_GAMEPAD_INPUT_RIGHT_STICK_LEFT },
        { GDOX_GAMEPAD_INPUT_LEFT_STICK_RIGHT, GDOX_GAMEPAD_INPUT_RIGHT_STICK_RIGHT }
    };

    float font = ImGui::GetFontSize();
    float available = ImGui::GetContentRegionAvail().x;
    bool horizontal = layout && (available >= 42 * font);
    float width = horizontal ? (available - font) * 0.5f : available;
    float control_width = 1.0f;
    float action_width = 1.4f;
    float input_width = 1.0f;
    int flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_SizingStretchProp;
    if (!layout)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
        control_width = ImGui::CalcTextSize("Control").x;
        action_width = 6 * font;
        input_width = ImGui::CalcTextSize("DOS input").x;
        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        {
            control_width = MAX(control_width, ImGui::CalcTextSize(gamepad_get_input_name(pad, i)).x);
            action_width = MAX(action_width, ImGui::CalcTextSize(bindings[i].action.c_str()).x);
            input_width = MAX(input_width, ImGui::CalcTextSize(bindings[i].keys.c_str()).x);
        }
        action_width = MIN(action_width, 11 * font);
        input_width = MIN(input_width, 7 * font);
        float padding = 6 * style.CellPadding.x + style.ItemSpacing.x;
        width = MIN(control_width + action_width + input_width + padding, screen.x * 0.90f);
        flags |= ImGuiTableFlags_NoSavedSettings;
    }

    int tables = layout ? 2 : 1;
    bool configure = false;
    ImGui::BeginGroup();

    for (int side = 0; side < tables; side++)
    {
        if (side && horizontal)
            ImGui::SameLine(0, font);
        else if (side)
            ImGui::Spacing();

        if (!ImGui::BeginTable(side ? "##gamepad_right" : "##gamepad_left", 3, flags, ImVec2(width, 0)))
            continue;

        const char* heading = layout ? (side ? "Right side" : "Left side") : "Control";
        ImGui::TableSetupColumn(heading, ImGuiTableColumnFlags_WidthStretch, control_width);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, action_width);
        ImGui::TableSetupColumn("DOS input", ImGuiTableColumnFlags_WidthStretch, input_width);
        ImGui::TableHeadersRow();

        for (int row = 0; row < GDOX_GAMEPAD_INPUT_COUNT / tables; row++)
        {
            int input = layout ? pairs[row][side] : row;
            ImGui::TableNextRow();
            if (draw_binding(pad, input, bindings[input], GamepadKeys::IsPressed(state, input), layout))
                configure = true;
        }

        ImGui::EndTable();
    }

    ImGui::EndGroup();

    if (configure)
        ImGui::OpenPopup("Gamepad Key Configuration");
    gui_popup_modal_gamepad_key();
}

static bool draw_binding(int pad, int input, const Gamepad_Binding& binding, bool down, bool layout)
{
    ImGui::TableSetColumnIndex(0);
    ImGui::PushID(input);

    if (down)
        ImGui::PushStyleColor(ImGuiCol_Text, (ImVec4)accent);
    const char* name = gamepad_get_input_name(pad, input);
    if (layout && (input >= GDOX_GAMEPAD_INPUT_LEFT_STICK_UP))
    {
        static const char* const directions[] = { "Stick Up", "Stick Down", "Stick Left", "Stick Right" };
        name = directions[(input - GDOX_GAMEPAD_INPUT_LEFT_STICK_UP) % 4];
    }
    ImGui::TextWrapped("%s", name);
    float height = ImGui::GetItemRectSize().y;
    if (down)
        ImGui::PopStyleColor();

    ImGui::TableSetColumnIndex(1);
    bool pushed = gui_push_game_source_color(binding.source);
    if (!binding.action.empty())
    {
        ImGui::TextWrapped("%s", binding.action.c_str());
        height = MAX(height, ImGui::GetItemRectSize().y);
    }

    ImGui::TableSetColumnIndex(2);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    if ((binding.source == Emu_Game_Source_User) && (binding.keys == "None"))
        ImGui::TextDisabled("%s", binding.keys.c_str());
    else
        ImGui::TextWrapped("%s", binding.keys.c_str());

    height = MAX(height, ImGui::GetItemRectSize().y);
    if (pushed)
        ImGui::PopStyleColor();

    ImGui::SetCursorScreenPos(pos);
    int flags = ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_NoAutoClosePopups;
    if (binding.mouse)
        flags |= ImGuiSelectableFlags_Disabled;
    bool clicked = ImGui::Selectable("##binding", false, flags, ImVec2(0, height));

    if (!binding.mouse && ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayNormal))
    {
        ImGui::BeginTooltip();
        ImGui::Text("%s: %s", gamepad_get_input_name(pad, input), binding.keys.c_str());
        if (binding.shortcut >= 0)
            ImGui::Text("%s takes priority. Change it in Shortcut Configuration.", binding.action.c_str());
        else if (binding.mouse)
            ImGui::TextUnformatted("Change this control in Mouse > Move Mouse With.");
        else
        {
            const char* assigned = GamepadKeys::GetTargetLabel(gamepad_get_target(pad, input));
            if (*assigned && (binding.keys != assigned))
                ImGui::Text("Keyboard mapping translates %s to %s.", assigned, binding.keys.c_str());
        }
        if (binding.source == Emu_Game_Source_User)
            ImGui::TextUnformatted("From global settings.");
        else
            gui_draw_game_source_tooltip(binding.source);
        ImGui::EndTooltip();
    }

    ImGui::PopID();

    if (clicked)
    {
        gui_configured_gamepad_pad = pad;
        gui_configured_gamepad_input = input;
    }

    return clicked;
}

static void draw_control(ImDrawList* draw, ImVec2 pos, ImVec2 radius, float scale, const char* text, bool pressed)
{
    ImU32 fill = pressed ? ImGui::GetColorU32(accent) : ImGui::GetColorU32(ImGuiCol_PopupBg);
    ImU32 ink = ImGui::GetColorU32(pressed ? ImGuiCol_PopupBg : ImGuiCol_Text);
    float rounding = MIN(radius.x, radius.y);
    draw->AddRectFilled(pos - radius, pos + radius, fill, rounding);
    draw->AddRect(pos - radius, pos + radius, ImGui::GetColorU32(ImGuiCol_Text, 0.4f), rounding);

    if (text)
    {
        ImFont* font = ImGui::GetFont();
        float size = MIN(15 * scale, ImGui::GetFontSize() * 1.8f * radius.x / ImGui::CalcTextSize(text).x);
        ImFontBaked* baked = font->GetFontBaked(size);
        float advance = 0;
        ImVec2 text_min(size, size);
        ImVec2 text_max(0, 0);

        for (const char* c = text; *c; c++)
        {
            const ImFontGlyph* glyph = baked->FindGlyph((ImWchar)*c);
            text_min.x = MIN(text_min.x, advance + glyph->X0);
            text_min.y = MIN(text_min.y, glyph->Y0);
            text_max.x = MAX(text_max.x, advance + glyph->X1);
            text_max.y = MAX(text_max.y, glyph->Y1);
            advance += glyph->AdvanceX;
        }

        ImVec2 start = pos - (text_min + text_max) * (0.5f * size / baked->Size);
        draw->AddText(font, size, ImVec2(roundf(start.x), roundf(start.y)), ink, text);
    }
}

static void draw_controller(int pad, const GDOX_Gamepad_State& state, float width)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float scale = MIN(width / 360.0f, ImGui::GetFontSize() / 18.0f);
    ImVec2 origin = ImGui::GetCursorScreenPos() + ImVec2(width * 0.5f, 4 * scale);
    SDL_Gamepad* controller = gamepad_controller[pad];
    SDL_GamepadType type = controller ? SDL_GetGamepadType(controller) : SDL_GAMEPAD_TYPE_STANDARD;
    bool symmetric = (type == SDL_GAMEPAD_TYPE_PS3) || (type == SDL_GAMEPAD_TYPE_PS4) || (type == SDL_GAMEPAD_TYPE_PS5);

    draw->PathLineTo(origin + ImVec2(-102, 43) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(-62, 43) * scale, origin + ImVec2(-60, 53) * scale,
        origin + ImVec2(0, 53) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(60, 53) * scale, origin + ImVec2(62, 43) * scale,
        origin + ImVec2(102, 43) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(151, 43) * scale, origin + ImVec2(165, 133) * scale,
        origin + ImVec2(170, 183) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(175, 233) * scale, origin + ImVec2(133, 230) * scale,
        origin + ImVec2(109, 200) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(75, 156) * scale, origin + ImVec2(81, 183) * scale,
        origin + ImVec2(0, 183) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(-81, 183) * scale, origin + ImVec2(-75, 156) * scale,
        origin + ImVec2(-109, 200) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(-133, 230) * scale, origin + ImVec2(-175, 233) * scale,
        origin + ImVec2(-170, 183) * scale);
    draw->PathBezierCubicCurveTo(origin + ImVec2(-165, 133) * scale, origin + ImVec2(-151, 43) * scale,
        origin + ImVec2(-104, 43) * scale);
    draw->PathFillConcave(ImGui::GetColorU32(ImGuiCol_Text, 0.16f));

    for (int side = 0; side < 2; side++)
    {
        int sign = side ? 1 : -1;
        const int controls[] = { GDOX_GAMEPAD_INPUT_L2 + side, GDOX_GAMEPAD_INPUT_L1 + side,
            GDOX_GAMEPAD_INPUT_BACK + side };
        const ImVec2 positions[] = { ImVec2(sign * 102, 10), ImVec2(sign * 102, 32), ImVec2(sign * 29, 79) };
        const ImVec2 radii[] = { ImVec2(24, 10), ImVec2(35, 10), ImVec2(23, 10) };

        for (int i = 0; i < 3; i++)
        {
            int input = controls[i];
            draw_control(draw, origin + positions[i] * scale, radii[i] * scale, scale,
                gamepad_get_input_name(pad, input), GamepadKeys::IsPressed(state, input));
        }

        int input = GDOX_GAMEPAD_INPUT_L3 + side;
        ImVec2 stick = origin + ((!side && !symmetric) ? ImVec2(-102, 99) : ImVec2(sign * 47, 138)) * scale;
        draw->AddCircleFilled(stick, 27 * scale, ImGui::GetColorU32(ImGuiCol_Text, 0.20f));
        ImVec2 axis(state.axes[side * 2] / 32768.0f, state.axes[side * 2 + 1] / 32768.0f);
        ImVec2 cap = stick + axis * (6 * scale);
        draw_control(draw, cap, ImVec2(18, 18) * scale, scale, gamepad_get_input_name(pad, input),
            GamepadKeys::IsPressed(state, input));
        if ((axis.x * axis.x + axis.y * axis.y) > 0.25f)
            draw->AddCircle(cap, 18 * scale, ImGui::GetColorU32(accent), 0, 2 * scale);
    }

    ImVec2 dpad = origin + (symmetric ? ImVec2(-102, 99) : ImVec2(-47, 138)) * scale;
    ImVec2 hub = ImVec2(9, 9) * scale;
    draw->AddRectFilled(dpad - hub, dpad + hub, ImGui::GetColorU32(ImGuiCol_PopupBg));
    ImVec2 buttons = origin + ImVec2(102, 99) * scale;
    const ImVec2 directions[] = { ImVec2(0, -1), ImVec2(0, 1), ImVec2(-1, 0), ImVec2(1, 0) };
    const int face[] = { GDOX_GAMEPAD_INPUT_Y, GDOX_GAMEPAD_INPUT_A, GDOX_GAMEPAD_INPUT_X, GDOX_GAMEPAD_INPUT_B };

    for (int i = 0; i < 4; i++)
    {
        ImVec2 center = dpad + directions[i] * (17 * scale);
        bool down = GamepadKeys::IsPressed(state, GDOX_GAMEPAD_INPUT_DPAD_UP + i);
        ImU32 fill = down ? ImGui::GetColorU32(accent) : ImGui::GetColorU32(ImGuiCol_PopupBg);
        draw->AddRectFilled(center - hub, center + hub, fill, scale * 3);
        ImVec2 tip = directions[i] * (4 * scale);
        ImVec2 edge(tip.y, -tip.x);
        draw->AddTriangleFilled(center + tip, center - tip + edge, center - tip - edge,
            ImGui::GetColorU32(down ? ImGuiCol_PopupBg : ImGuiCol_Text));
        ImVec2 button = buttons + directions[i] * (26 * scale);
        bool pressed = GamepadKeys::IsPressed(state, face[i]);
        draw_control(draw, button, ImVec2(15, 15) * scale, scale, symmetric ? NULL : gamepad_get_input_name(pad, face[i]),
            pressed);

        if (symmetric)
        {
            ImU32 ink = ImGui::GetColorU32(pressed ? ImGuiCol_PopupBg : ImGuiCol_Text);
            float r = 7 * scale;
            float line = 2 * scale;
            if (i == 0)
                draw->AddTriangle(button + ImVec2(0, -r), button + ImVec2(r, r), button + ImVec2(-r, r), ink, line);
            else if (i == 1)
            {
                draw->AddLine(button - ImVec2(r, r), button + ImVec2(r, r), ink, line);
                draw->AddLine(button - ImVec2(r, -r), button + ImVec2(r, -r), ink, line);
            }
            else if (i == 2)
                draw->AddRect(button - ImVec2(r, r), button + ImVec2(r, r), ink, 0, line);
            else
                draw->AddCircle(button, r, ink, 0, line);
        }
    }

    ImGui::Dummy(ImVec2(width, 230 * scale));
}
