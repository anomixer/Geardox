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

#define GUI_DEBUG_VIDEO_IMPORT
#include "gui_debug_video.h"

#include "imgui.h"
#include "geardox.h"
#include "system/machine_profiles.h"
#include "system/scheduler.h"
#include "video/video.h"
#include "video/mc6845.h"
#include "video/voodoo.h"
#include "video/voodoo_dac.h"
#include "video/voodoo_trex.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "../ogl_renderer.h"
#include "gui_debug_constants.h"
#include "gui_debug_widgets.h"

static void draw_flag(bool on);
static void sequencer_write_callback(u16 address, u8 value, void* user_data);
static void graphics_write_callback(u16 address, u8 value, void* user_data);
static void attribute_write_callback(u16 address, u8 value, void* user_data);
static void crtc_write_callback(u16 address, u8 value, void* user_data);
static void misc_write_callback(u16 address, u8 value, void* user_data);
static void draw_register_title(const char* title, int index, const char* extra);
static bool begin_register_table(const char* id);
static void draw_register_row(const char* reg, const char* name, u16 address, u8 value, bool current,
    RegisterWriteCallback8 callback, Video* video);
static void draw_register_file(const char* id, const char* prefix, const char* const* names, const u8* values, int first,
    int count, int index, RegisterWriteCallback8 callback, Video* video);
static const char* cga_mode_name(Video* video);
static double get_refresh(Video* video);
static const char* cirrus_mode_name(Video* video, char* buffer, size_t size);
static void setup_video_columns(void);
static void draw_video_card(Video* video, const char* mode);
static void draw_vga_display(Video* video, bool present);
static void draw_vga_beam(Video* video);
static void draw_vga_scanout(Video* video);
static void draw_vga_memory(Video* video);
static void draw_ega(Video* video);
static void draw_cga_display(Video* video, bool present);
static void draw_cga_beam(Video* video);
static void draw_cga_6845(Video* video);
static void draw_cga_registers(Video* video);
static void draw_hercules_registers(Video* video);
static void draw_cirrus(Video* video, bool present);
static void draw_cirrus_blt(Video* video);
static void draw_cirrus_cursor(Video* video);
static void mc6845_write_callback(u16 address, u8 value, void* user_data);
static void cga_write_callback(u16 address, u8 value, void* user_data);
static void hercules_write_callback(u16 address, u8 value, void* user_data);
static void draw_palette_indices(void);
static void draw_color(int index, u32 color, const u8* components);
static ImVec4 to_imgui_color(u32 color);
typedef void (*VoodooValueCallback)(Voodoo* voodoo, int index);

static Voodoo* get_voodoo(void);
static void draw_voodoo_grid(const char* id, const char* const* labels, int count, int pairs, const int* widths,
    Voodoo* voodoo, VoodooValueCallback draw_value);
static void draw_voodoo_flag(const char* label, bool on, const ImVec4& color);
static void draw_voodoo_board_value(Voodoo* voodoo, int index);
static void draw_voodoo_video_value(Voodoo* voodoo, int index);
static void draw_voodoo_counter_value(Voodoo* voodoo, int index);
static void draw_voodoo_triangle_value(Voodoo* voodoo, int index);
static void draw_voodoo_fbi_value(Voodoo* voodoo, int index);
static void draw_voodoo_trex_value(Voodoo* voodoo, int index);
static void draw_voodoo2_value(Voodoo* voodoo, int index);
static void draw_voodoo2_trex_value(Voodoo* voodoo, int index);
static void draw_trex_value(const VoodooTrex::VoodooTrex_State* trex, int index);

static const char* const k_voodoo_functions[8] = { "NEVER", "<", "==", "<=", ">", "!=", ">=", "ALWAYS" };
static const char* const k_voodoo_formats[16] = { "RGB332", "YIQ422", "A8", "I8", "AI44", "P8", "RSVD6", "RSVD7",
    "ARGB8332", "AYIQ8422", "RGB565", "ARGB1555", "ARGB4444", "AI88", "AP88", "RSVD15" };
static const char* const k_voodoo_blend[16] = { "ZERO", "SRC_A", "COLOR", "DST_A", "ONE", "1-SRC_A", "1-COLOR",
    "1-DST_A", "RSVD8", "RSVD9", "RSVD10", "RSVD11", "RSVD12", "RSVD13", "RSVD14", "SAT/PREFOG" };
static const char* const k_voodoo_rgb_select[4] = { "ITERATED", "TEXTURE", "COLOR1", "LFB" };

static const char* mode_name(Video* video)
{
    if (video->IsTextMode())
        return "TEXT";

    switch (video->GetShiftFormat())
    {
        case Video::VIDEO_FORMAT_PLANAR:
            return video->IsPacked() ? "PLANAR, 8-BIT PIXELS" : "PLANAR";
        case Video::VIDEO_FORMAT_CGA:
            return video->IsPacked() ? "CGA, 8-BIT PIXELS" : "CGA";
        default:
            return video->IsPacked() ? "256 COLORS" : "256 SHIFT, 4-BIT PIXELS";
    }
}

void gui_debug_window_vga(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(156, 172), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(504, 529), ImGuiCond_FirstUseEver);
    ImGui::Begin("VGA", &config_debug.show_vga);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    bool present = !video->Uses6845();

    draw_video_card(video, present ? mode_name(video) : NULL);
    ImGui::BeginDisabled(!present);
    draw_vga_display(video, present);
    draw_vga_beam(video);
    draw_vga_scanout(video);
    draw_vga_memory(video);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!video->IsEGA());
    draw_ega(video);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cga(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(170, 186), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(498, 521), ImGuiCond_FirstUseEver);
    ImGui::Begin("CGA and Hercules", &config_debug.show_cga);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    bool present = video->Uses6845();

    draw_video_card(video, present ? cga_mode_name(video) : NULL);
    ImGui::BeginDisabled(!present);
    draw_cga_display(video, present);
    draw_cga_beam(video);
    draw_cga_6845(video);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!video->IsCGA());
    draw_cga_registers(video);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!video->IsHercules());
    draw_hercules_registers(video);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cirrus(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(184, 200), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(500, 537), ImGuiCond_FirstUseEver);
    ImGui::Begin("Cirrus Logic", &config_debug.show_cirrus);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    bool present = video->IsCirrus();
    char mode[96];

    draw_video_card(video, cirrus_mode_name(video, mode, sizeof(mode)));
    ImGui::BeginDisabled(!present);
    draw_cirrus(video, present);
    draw_cirrus_blt(video);
    draw_cirrus_cursor(video);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cga_registers(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(211, 153), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460, 409), ImGuiCond_FirstUseEver);
    ImGui::Begin("CGA and Hercules Registers", &config_debug.show_cga_registers);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    Video::Video_State* state = video->GetState();
    MC6845::MC6845_State* crtc = video->GetMC6845()->GetState();
    bool present = video->Uses6845();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    draw_video_card(video, present ? cga_mode_name(video) : NULL);
    ImGui::BeginDisabled(!present);

    if (ImGui::BeginTable("##cga_register_files", 2, flags))
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        draw_register_title(video->IsHercules() ? "6845 3B4h" : "6845 3D4h", crtc->index, "");
        draw_register_file("##cga_6845", "R", k_debug_mc6845_register_names, crtc->registers, 0, MC6845_REGISTER_COUNT,
            crtc->index, mc6845_write_callback, video);

        ImGui::TableNextColumn();
        ImGui::BeginDisabled(!video->IsCGA());
        draw_register_title("CGA", -1, "");

        if (begin_register_table("##cga_card"))
        {
            draw_register_row("3D8h", "MODE", 0, state->cga_mode, false, cga_write_callback, video);
            draw_register_row("3D9h", "COLOR", 1, state->cga_color, false, cga_write_callback, video);
            draw_register_row("3DAh", "STATUS", 2, video->Peek(0x3DA, clocks), false, NULL, video);
            ImGui::EndTable();
        }

        ImGui::EndDisabled();
        ImGui::NewLine();
        ImGui::BeginDisabled(!video->IsHercules());
        draw_register_title("HERCULES", -1, "");

        if (begin_register_table("##hercules_card"))
        {
            draw_register_row("3B8h", "MODE", 0, state->hercules_mode, false, hercules_write_callback, video);
            draw_register_row("3BFh", "CONFIG", 7, state->hercules_config, false, hercules_write_callback, video);
            draw_register_row("3BAh", "STATUS", 2, video->Peek(0x3BA, clocks), false, NULL, video);
            ImGui::EndTable();
        }

        ImGui::EndDisabled();

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_vga_registers(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(197, 139), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(677, 530), ImGuiCond_FirstUseEver);
    ImGui::Begin("VGA Registers", &config_debug.show_vga_registers);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    Video::Video_State* state = video->GetState();
    bool present = !video->Uses6845();
    bool color = (state->misc & 0x01) != 0;
    u8 status = video->Peek(color ? 0x3DA : 0x3BA, emu_get_core()->GetScheduler()->GetClocks());
    ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    draw_video_card(video, present ? mode_name(video) : NULL);
    ImGui::BeginDisabled(!present);

    if (ImGui::BeginTable("##vga_register_files", 3, flags))
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        draw_register_title("GENERAL", -1, "");

        if (begin_register_table("##vga_general"))
        {
            draw_register_row("3C2h", "MISC OUTPUT", 0, state->misc, false, misc_write_callback, video);
            draw_register_row(color ? "3DAh" : "3BAh", "INPUT STAT1", 1, status, false, NULL, video);
            ImGui::EndTable();
        }

        ImGui::NewLine();
        draw_register_title("SEQUENCER 3C4h", state->sequencer_index, "");
        draw_register_file("##vga_sr", "SR", k_debug_sequencer_register_names, state->sequencer, 0, VIDEO_SEQUENCER_COUNT,
            state->sequencer_index & 0x1F, sequencer_write_callback, video);
        ImGui::NewLine();
        draw_register_title("GRAPHICS 3CEh", state->graphics_index, "");
        draw_register_file("##vga_gr", "GR", k_debug_graphics_register_names, state->graphics, 0, VIDEO_GRAPHICS_COUNT,
            state->graphics_index, graphics_write_callback, video);

        ImGui::TableNextColumn();
        draw_register_title(color ? "CRTC 3D4h" : "CRTC 3B4h", state->crtc_index, "");
        draw_register_file("##vga_cr", "CR", k_debug_crtc_register_names, state->crtc, 0, VIDEO_CRTC_COUNT,
            state->crtc_index, crtc_write_callback, video);

        ImGui::TableNextColumn();
        draw_register_title("ATTRIBUTE 3C0h", state->attribute_index, state->attribute_data ? " DATA" : " INDEX");
        draw_register_file("##vga_ar", "AR", k_debug_attribute_register_names, state->attribute, 0,
            VIDEO_ATTRIBUTE_COUNT, state->attribute_index & 0x1F, attribute_write_callback, video);

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cirrus_registers(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(225, 167), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(679, 563), ImGuiCond_FirstUseEver);
    ImGui::Begin("Cirrus Registers", &config_debug.show_cirrus_registers);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    Video::Video_State* state = video->GetState();
    bool present = video->IsCirrus();
    bool color = (state->misc & 0x01) != 0;
    char mode[96];
    u8 crtc[VIDEO_CRTC_EXT_COUNT];
    ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    memcpy(crtc, state->crtc, sizeof(crtc));
    crtc[k_video_cr_index_readback] = state->attribute_index;

    draw_video_card(video, cirrus_mode_name(video, mode, sizeof(mode)));
    ImGui::BeginDisabled(!present);

    if (ImGui::BeginTable("##cirrus_register_files", 3, flags))
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        draw_register_title("SEQUENCER 3C4h", state->sequencer_index, "");
        draw_register_file("##cirrus_sr", "SR", k_debug_cirrus_sequencer_register_names, state->sequencer, 0x05, 27,
            state->sequencer_index & 0x1F, sequencer_write_callback, video);

        ImGui::TableNextColumn();
        draw_register_title("GRAPHICS 3CEh", state->graphics_index, "");
        draw_register_file("##cirrus_gr", "GR", k_debug_cirrus_graphics_register_names, state->graphics, 0x09, 9,
            state->graphics_index, graphics_write_callback, video);
        ImGui::NewLine();
        draw_register_title(color ? "CRTC 3D4h" : "CRTC 3B4h", state->crtc_index, "");
        draw_register_file("##cirrus_cr", "CR", k_debug_cirrus_crtc_register_names, state->crtc, 0x19, 5,
            state->crtc_index, crtc_write_callback, video);
        draw_register_file("##cirrus_id", "CR", k_debug_cirrus_id_register_names, crtc, 0x25, 3,
            state->crtc_index, NULL, video);

        ImGui::TableNextColumn();
        draw_register_title("BITBLT 3CEh", state->graphics_index, "");
        draw_register_file("##cirrus_blt", "GR", k_debug_cirrus_blt_register_names, state->graphics, 0x20, 26,
            state->graphics_index, graphics_write_callback, video);

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_palettes(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(279, 173), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(401, 473), ImGuiCond_FirstUseEver);
    ImGui::Begin("Palettes", &config_debug.show_palettes);

    ImGui::PushFont(gui_default_font);

    Video* video = emu_get_core()->GetVideo();
    Video::Video_State* state = video->GetState();
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    if (video->IsCGA())
    {
        ImGui::TextColored(violet, "COLOR"); ImGui::SameLine();
        ImGui::TextColored(white, "$%02X", state->cga_color); ImGui::SameLine();
        ImGui::TextColored(violet, " OUTPUT"); ImGui::SameLine();
        ImGui::TextColored(white, "%s", video->IsCGAComposite() ? "COMPOSITE" : "RGB");
    }
    else if (video->IsHercules())
    {
        ImGui::TextColored(violet, "MONITOR"); ImGui::SameLine();
        ImGui::TextColored(white, "MONOCHROME, 4 LEVELS");
    }
    else if (video->IsEGA())
    {
        ImGui::TextColored(violet, "MONITOR"); ImGui::SameLine();
        ImGui::TextColored(white, "%s", video->IsEGA350Lines() ? "350 LINES, 64 COLORS" : "200 LINES, 16 COLORS");
    }
    else
    {
        ImGui::TextColored(violet, "PEL MASK"); ImGui::SameLine();
        ImGui::TextColored(white, "$%02X", state->pel_mask); ImGui::SameLine();
        ImGui::TextColored(violet, " ADDRESS"); ImGui::SameLine();
        ImGui::TextColored(white, "$%02X", state->dac_address); ImGui::SameLine();
        ImGui::TextColored(violet, " INDEX"); ImGui::SameLine();
        ImGui::TextColored(white, "$%02X", state->dac_index);
    }

    ImGui::PopFont();

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2.0f, 2.0f));

    if (video->Uses6845() && ImGui::BeginTabBar("##cga_palette_tabs"))
    {
        if (ImGui::BeginTabItem(video->IsHercules() ? "LEVELS" : "IRGB"))
        {
            ImGui::PushFont(gui_default_font);

            if (ImGui::BeginTable("##palette_cga", 17, flags))
            {
                ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00").x);

                for (int i = 0; i < 16; i++)
                    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());

                draw_palette_indices();
                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                for (int i = 0; i < (video->IsHercules() ? 4 : 16); i++)
                {
                    ImGui::TableNextColumn();
                    draw_color(i, video->IsHercules() ? Video::GetHerculesColor(i) : video->GetCGAColor(i), NULL);
                }

                ImGui::EndTable();
            }

            ImGui::PopFont();
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
    else if (!video->Uses6845() && ImGui::BeginTabBar("##palette_tabs"))
    {
        if (ImGui::BeginTabItem("ATTRIBUTE"))
        {
            ImGui::PushFont(gui_default_font);

            if (ImGui::BeginTable("##palette_attribute", 17, flags))
            {
                ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00").x);

                for (int i = 0; i < 16; i++)
                    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());

                draw_palette_indices();
                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                for (int i = 0; i < 16; i++)
                {
                    ImGui::TableNextColumn();
                    draw_color(i, video->GetAttributeColor(i), NULL);
                }

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(violet, "AR");

                for (int i = 0; i < 16; i++)
                {
                    ImGui::TableNextColumn();
                    ImGui::TextColored(white, "%02X", state->attribute[i]);
                }

                ImGui::EndTable();
            }

            ImGui::PopFont();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(video->IsEGA() ? "MONITOR" : "DAC"))
        {
            ImGui::PushFont(gui_default_font);

            if (ImGui::BeginTable("##palette_dac", 17, flags))
            {
                ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00").x);

                for (int i = 0; i < 16; i++)
                    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());

                draw_palette_indices();

                for (int row = 0; row < 16; row++)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(orange, "%02X", row * 16);

                    for (int i = 0; i < 16; i++)
                    {
                        int index = row * 16 + i;
                        ImGui::TableNextColumn();
                        draw_color(index, video->GetDACColor(index), video->IsEGA() ? NULL : state->dac[index]);
                    }
                }

                ImGui::EndTable();
            }

            ImGui::PopFont();
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::PopStyleVar();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_flag(bool on)
{
    ImGui::TextColored(on ? green : gray, "%s", on ? "ON" : "OFF");
}

static void sequencer_write_callback(u16 address, u8 value, void* user_data)
{
    Video* video = (Video*)user_data;
    Video::Video_State* state = video->GetState();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u8 saved = state->sequencer_index;
    u8 index = (u8)address;

    if (video->IsCirrus() && ((address == k_video_sr_cursor_x) || (address == k_video_sr_cursor_y)))
        index |= (u8)(((address == k_video_sr_cursor_x ? state->cursor_x : state->cursor_y) & 0x07) << 5);

    video->Write(0x3C4, index, clocks);
    video->Write(0x3C5, value, clocks);
    video->Write(0x3C4, saved, clocks);
}

static void graphics_write_callback(u16 address, u8 value, void* user_data)
{
    Video* video = (Video*)user_data;
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u8 saved = video->GetState()->graphics_index;

    video->Write(0x3CE, (u8)address, clocks);
    video->Write(0x3CF, value, clocks);
    video->Write(0x3CE, saved, clocks);
}

// The flip-flop and the palette access bit stay as the program left them
static void attribute_write_callback(u16 address, u8 value, void* user_data)
{
    Video* video = (Video*)user_data;
    Video::Video_State* state = video->GetState();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u8 saved = state->attribute_index;
    bool data = state->attribute_data;

    state->attribute_data = false;
    video->Write(0x3C0, (u8)address, clocks);
    video->Write(0x3C0, value, clocks);
    video->Write(0x3C0, saved, clocks);
    state->attribute_data = data;
}

static void crtc_write_callback(u16 address, u8 value, void* user_data)
{
    Video* video = (Video*)user_data;
    Video::Video_State* state = video->GetState();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u16 port = (state->misc & 0x01) != 0 ? 0x3D4 : 0x3B4;
    u8 saved = state->crtc_index;

    video->Write(port, (u8)address, clocks);
    video->Write((u16)(port + 1), value, clocks);
    video->Write(port, saved, clocks);
}

static void mc6845_write_callback(u16 address, u8 value, void* user_data)
{
    Video* video = (Video*)user_data;
    GeardoxCore* core = emu_get_core();
    u8 saved = video->GetMC6845()->GetIndex();
    u16 port = video->IsHercules() ? 0x3B4 : 0x3D4;

    core->DebugWritePort(port, address, 8);
    core->DebugWritePort((u16)(port + 1), value, 8);
    core->DebugWritePort(port, saved, 8);
}

static void cga_write_callback(u16 address, u8 value, void* user_data)
{
    UNUSED(user_data);
    emu_get_core()->DebugWritePort((u16)(0x3D8 + address), value, 8);
}

static void hercules_write_callback(u16 address, u8 value, void* user_data)
{
    UNUSED(user_data);
    emu_get_core()->DebugWritePort((u16)(0x3B8 + address), value, 8);
}

static void misc_write_callback(u16 address, u8 value, void* user_data)
{
    UNUSED(address);
    ((Video*)user_data)->Write(0x3C2, value, emu_get_core()->GetScheduler()->GetClocks());
}

static void draw_register_title(const char* title, int index, const char* extra)
{
    ImGui::TextColored(cyan, "%s", title);

    if (index >= 0)
    {
        ImGui::SameLine();
        ImGui::TextColored(gray, "INDEX $%02X%s", index, extra);
    }

    ImGui::Separator();
}

static bool begin_register_table(const char* id)
{
    static const int k_widths[4] = { 4, 11, 3, 9 };

    if (!ImGui::BeginTable(id, 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX | ImGuiTableFlags_RowBg))
        return false;

    gui_debug_fixed_columns(k_widths, 4);
    return true;
}

static void draw_register_row(const char* reg, const char* name, u16 address, u8 value, bool current,
    RegisterWriteCallback8 callback, Video* video)
{
    ImGui::TableNextRow();

    if (current)
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(dark_blue));

    ImGui::TableNextColumn();
    ImGui::TextColored(cyan, "%s", reg);
    ImGui::TableNextColumn();
    ImGui::TextColored(violet, "%s", name);
    ImGui::TableNextColumn();
    ImGui::PushID(reg);
    EditableRegister8(NULL, NULL, address, value, callback, video, EditableRegisterFlags_None);
    ImGui::PopID();
    ImGui::TableNextColumn();
    gui_debug_draw_binary(value, 1, gray, false);
}

static void draw_register_file(const char* id, const char* prefix, const char* const* names, const u8* values, int first,
    int count, int index, RegisterWriteCallback8 callback, Video* video)
{
    if (!begin_register_table(id))
        return;

    for (int i = 0; i < count; i++)
    {
        char reg[8];
        snprintf(reg, sizeof(reg), "%s%02X", prefix, first + i);
        draw_register_row(reg, names[i], (u16)(first + i), values[first + i], (first + i) == index, callback, video);
    }

    ImGui::EndTable();
}

static const char* cga_mode_name(Video* video)
{
    if (video->IsHercules())
        return video->IsHerculesGraphics() ? "GRAPHICS" : "80X25 TEXT";

    u8 mode = video->GetState()->cga_mode;

    if ((mode & 0x02) == 0)
        return (mode & 0x01) != 0 ? "80X25 TEXT" : "40X25 TEXT";

    return (mode & 0x10) != 0 ? "640X200" : "320X200";
}

static const char* cirrus_mode_name(Video* video, char* buffer, size_t size)
{
    if (!video->IsCirrus() || !video->GetState()->running)
        return NULL;

    if (video->IsExtendedMode())
        snprintf(buffer, size, "%dx%d, %u BPP, %u BYTES PER ROW, %.2f Hz", video->GetFrameWidth(),
            video->GetFrameHeight(), video->GetExtendedBytesPerPixel() * 8, video->GetOffsetRegister() * 8,
            get_refresh(video));
    else
        snprintf(buffer, size, "%dx%d, %s, %.2f Hz", video->GetFrameWidth(), video->GetFrameHeight(), mode_name(video),
            get_refresh(video));

    return buffer;
}

static double get_refresh(Video* video)
{
    Video::Video_State* state = video->GetState();
    double dots = (double)state->frame_lines * state->frame_line_dots;

    return dots > 0.0 ? state->frame_dot_clock / dots : 0.0;
}

static void setup_video_columns(void)
{
    static const int k_widths[6] = { 10, 12, 10, 11, 10, 11 };
    gui_debug_fixed_columns(k_widths, 6);
}

static void draw_video_card(Video* video, const char* mode)
{
    float character = ImGui::CalcTextSize("0").x;

    if (!ImGui::BeginTable("##video_card", 2, ImGuiTableFlags_SizingFixedFit))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    gui_debug_grid_label("CARD");
    ImGui::TextColored(white, "%s, %u KB", k_video_cards[video->GetCard()].name, video->GetVRAMSize() / 1024);
    gui_debug_grid_label("MODE");

    if (IsValidPointer(mode))
        ImGui::TextColored(blue, "%s", mode);
    else
        ImGui::TextColored(gray, "--");

    ImGui::EndTable();
}

static void draw_vga_display(Video* video, bool present)
{
    Video::Video_State* state = video->GetState();
    bool running = state->running;
    double dot_clock = state->frame_dot_clock / 1000000.0;

    ImGui::TextColored(cyan, "%s", present ? "DISPLAY" : "NO VGA"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_display", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("RUNNING");
    draw_flag(running);
    gui_debug_grid_label("BLANK");
    ImGui::TextColored(video->IsScreenBlank() ? yellow : gray, "%s", video->IsScreenBlank() ? "YES" : "NO");
    gui_debug_grid_label("BLOCK");
    ImGui::TextColored(white, "%s", (state->misc & 0x01) != 0 ? "3Dx COLOR" : "3Bx MONO");

    ImGui::TableNextRow();
    gui_debug_grid_label("FRAME");
    ImGui::TextColored(white, "%dx%d", video->GetFrameWidth(), video->GetFrameHeight());
    gui_debug_grid_label("DISPLAY");
    ImGui::TextColored(white, "%dx%d", video->GetDisplayWidth(), video->GetDisplayHeight());
    gui_debug_grid_label("OVERSCAN");
    ImGui::ColorButton("##overscan", to_imgui_color(video->GetOverscanColor()), ImGuiColorEditFlags_NoTooltip |
        ImGuiColorEditFlags_NoDragDrop, ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()));

    ImGui::TableNextRow();
    gui_debug_grid_label("DOT CLOCK");

    if (running)
        ImGui::TextColored(orange, "%.3f MHz", dot_clock);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("LINE RATE");

    if (running)
        ImGui::TextColored(orange, "%.2f kHz", dot_clock * 1000.0 / state->frame_line_dots);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("REFRESH");

    if (running)
        ImGui::TextColored(orange, "%.2f Hz", get_refresh(video));
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextRow();
    gui_debug_grid_label("LINE");
    ImGui::TextColored(white, "%u DOTS", state->frame_line_dots);
    gui_debug_grid_label("LINES");
    ImGui::TextColored(white, "%u", state->frame_lines);
    gui_debug_grid_label("ACTIVE");
    ImGui::TextColored(white, "%u", state->display_lines);

    ImGui::TableNextRow();
    gui_debug_grid_label("RETRACE");
    ImGui::TextColored(white, "%u-%u", state->retrace_start, state->retrace_end);

    ImGui::EndTable();
}

static void draw_vga_beam(Video* video)
{
    Video::Video_State* state = video->GetState();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u8 status = video->GetSyncStatus(clocks);

    ImGui::NewLine(); ImGui::TextColored(cyan, "BEAM"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_beam", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("LINE");
    ImGui::TextColored(white, "%u", video->GetBeamLine(clocks));
    gui_debug_grid_label("DOT");
    ImGui::TextColored(white, "%u", video->GetBeamDot(clocks));
    gui_debug_grid_label("VERT IRQ");
    ImGui::TextColored(state->vertical_interrupt ? yellow : gray, "%s", state->vertical_interrupt ? "PENDING" : "CLEAR");

    ImGui::TableNextRow();
    gui_debug_grid_label("DISPLAY EN");
    draw_flag((status & 0x01) == 0);
    gui_debug_grid_label("RETRACE");
    draw_flag((status & 0x08) != 0);
    gui_debug_grid_label("IRQ OUT");
    draw_flag((state->crtc[k_video_cr_retrace_end] & 0x20) == 0);

    ImGui::EndTable();
}

static void draw_vga_scanout(Video* video)
{
    Video::Video_State* state = video->GetState();
    const u8* crtc = state->crtc;

    ImGui::NewLine(); ImGui::TextColored(cyan, "SCANOUT"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_scanout", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("START");
    ImGui::TextColored(white, "$%04X", video->GetStartAddress());
    gui_debug_grid_label("LATCHED");
    ImGui::TextColored(white, "$%04X", state->start_address);
    gui_debug_grid_label("OFFSET");
    ImGui::TextColored(white, "%u", crtc[k_video_cr_offset]);

    ImGui::TableNextRow();
    gui_debug_grid_label("ADDRESS");
    ImGui::TextColored(white, "$%04X", state->row_address & 0xFFFF);
    gui_debug_grid_label("ROW SCAN");
    ImGui::TextColored(white, "%u", state->row_scan);
    gui_debug_grid_label("LINE CMP");
    ImGui::TextColored(white, "%u", video->GetLineCompare());

    ImGui::TableNextRow();
    gui_debug_grid_label("PIXEL PAN");
    ImGui::TextColored(white, "%u", state->attribute[k_video_ar_panning]);
    gui_debug_grid_label("BYTE PAN");
    ImGui::TextColored(white, "%u", (crtc[k_video_cr_preset_row] >> 5) & 0x03);
    gui_debug_grid_label("CURSOR");
    ImGui::TextColored(white, "$%04X %u-%u", video->GetCursorAddress(), crtc[k_video_cr_cursor_start] & 0x1F,
        crtc[k_video_cr_cursor_end] & 0x1F);

    ImGui::EndTable();
}

static void draw_vga_memory(Video* video)
{
    static const char* const k_windows[4] = { "A0000 128K", "A0000 64K", "B0000 32K", "B8000 32K" };
    Video::Video_State* state = video->GetState();
    u8 memory_mode = state->sequencer[k_video_sr_memory_mode];

    ImGui::NewLine(); ImGui::TextColored(cyan, "VIDEO MEMORY"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_memory", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("WINDOW");
    ImGui::TextColored((state->misc & 0x02) != 0 ? white : gray, "%s",
        k_windows[(state->graphics[k_video_gr_misc] >> 2) & 0x03]);
    gui_debug_grid_label("LATCH");
    ImGui::TextColored(white, "$%08X", state->latch);
    gui_debug_grid_label("MAP MASK");
    ImGui::TextColored(white, "$%X", state->sequencer[k_video_sr_map_mask]);

    ImGui::TableNextRow();
    gui_debug_grid_label("CHAIN-4");
    draw_flag((memory_mode & 0x08) != 0);
    gui_debug_grid_label("ODD/EVEN");
    draw_flag((memory_mode & 0x04) == 0);
    gui_debug_grid_label("DIRECT");
    draw_flag(video->IsDirectMapped());

    ImGui::TableNextRow();
    gui_debug_grid_label("WRITE MODE");
    ImGui::TextColored(white, "%u", state->graphics[k_video_gr_mode] & 0x03);
    gui_debug_grid_label("READ MODE");
    ImGui::TextColored(white, "%u", (state->graphics[k_video_gr_mode] >> 3) & 0x01);

    ImGui::EndTable();
}

static void draw_ega(Video* video)
{
    static const char* const k_mux[4] = { "R, B", "b, G", "r, g", "NONE" };
    Video::Video_State* state = video->GetState();
    u8 switches = video->GetEGASwitches();

    ImGui::NewLine(); ImGui::TextColored(cyan, "%s", video->IsEGA() ? "EGA" : "NO EGA"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_ega", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("MONITOR");
    ImGui::TextColored(white, "%s", video->IsEGA350Lines() ? "350 LINES" : "200 LINES");
    gui_debug_grid_label("SWITCHES");
    ImGui::TextColored(white, "%X (%d%d%d%d)", switches, (switches >> 3) & 1, (switches >> 2) & 1, (switches >> 1) & 1,
        switches & 1);
    gui_debug_grid_label("SENSE");
    ImGui::TextColored(white, "SWITCH %d", 4 - ((state->misc >> 2) & 0x03));

    ImGui::TableNextRow();
    gui_debug_grid_label("STATUS MUX");
    ImGui::TextColored(white, "%s", k_mux[(state->attribute[k_video_ar_plane_enable] >> 4) & 0x03]);
    gui_debug_grid_label("GR POS 1");
    ImGui::TextColored(white, "%u", state->ega_position[0]);
    gui_debug_grid_label("GR POS 2");
    ImGui::TextColored(white, "%u", state->ega_position[1]);

    ImGui::EndTable();
}

static void draw_cga_display(Video* video, bool present)
{
    Video::Video_State* state = video->GetState();
    u8 mode = video->IsHercules() ? state->hercules_mode : state->cga_mode;
    bool running = state->running;
    double dot_clock = state->frame_dot_clock / 1000000.0;

    ImGui::TextColored(cyan, "%s", present ? "DISPLAY" : "NO CGA OR HERCULES"); ImGui::Separator();

    if (!ImGui::BeginTable("##cga_display", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("RUNNING");
    draw_flag(running);
    gui_debug_grid_label("VIDEO");
    draw_flag((mode & 0x08) != 0);
    gui_debug_grid_label("OUTPUT");
    ImGui::TextColored(white, "%s", video->IsHercules() ? "MONO" : (video->IsCGAComposite() ? "COMPOSITE" : "RGB"));

    ImGui::TableNextRow();
    gui_debug_grid_label("FRAME");
    ImGui::TextColored(white, "%dx%d", video->GetFrameWidth(), video->GetFrameHeight());
    gui_debug_grid_label("DISPLAY");
    ImGui::TextColored(white, "%dx%d", video->GetDisplayWidth(), video->GetDisplayHeight());
    gui_debug_grid_label("REFRESH");

    if (running)
        ImGui::TextColored(orange, "%.2f Hz", get_refresh(video));
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextRow();
    gui_debug_grid_label("LINE RATE");

    if (running)
        ImGui::TextColored(orange, "%.2f kHz", dot_clock * 1000.0 / state->frame_line_dots);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("LINE");
    ImGui::TextColored(white, "%u DOTS", state->frame_line_dots);
    gui_debug_grid_label("RETRACE");
    ImGui::TextColored(white, "%u-%u", state->retrace_start, state->retrace_end);

    ImGui::TableNextRow();
    gui_debug_grid_label("LINES");
    ImGui::TextColored(white, "%u", state->frame_lines);
    gui_debug_grid_label("ACTIVE");
    ImGui::TextColored(white, "%u", state->display_lines);

    ImGui::EndTable();
}

static void draw_cga_beam(Video* video)
{
    Video::Video_State* state = video->GetState();
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u8 status = video->GetSyncStatus(clocks);

    ImGui::NewLine(); ImGui::TextColored(cyan, "BEAM"); ImGui::Separator();

    if (!ImGui::BeginTable("##cga_beam", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("LINE");
    ImGui::TextColored(white, "%u", video->GetBeamLine(clocks));
    gui_debug_grid_label("DOT");
    ImGui::TextColored(white, "%u", video->GetBeamDot(clocks));
    gui_debug_grid_label("ADDRESS");
    ImGui::TextColored(white, "$%04X", state->row_address & 0x3FFF);

    ImGui::TableNextRow();
    gui_debug_grid_label("DISPLAY EN");
    draw_flag((status & 0x01) == 0);
    gui_debug_grid_label("RETRACE");
    draw_flag((status & 0x08) != 0);
    gui_debug_grid_label("ROW SCAN");
    ImGui::TextColored(white, "%u", state->row_scan);

    ImGui::EndTable();
}

static void draw_cga_6845(Video* video)
{
    static const char* const k_cursor_modes[4] = { "BLINK", "OFF", "BLINK", "BLINK" };
    MC6845* mc6845 = video->GetMC6845();
    const u8* r = mc6845->GetState()->registers;

    ImGui::NewLine(); ImGui::TextColored(cyan, "6845"); ImGui::Separator();

    if (!ImGui::BeginTable("##cga_6845", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("H TOTAL");
    ImGui::TextColored(white, "%u CHARS", r[k_mc6845_horizontal_total] + 1);
    gui_debug_grid_label("H DISPLAY");
    ImGui::TextColored(white, "%u CHARS", r[k_mc6845_horizontal_displayed]);
    gui_debug_grid_label("H SYNC");
    ImGui::TextColored(white, "%u, %u WIDE", r[k_mc6845_horizontal_sync], r[k_mc6845_sync_width]);

    ImGui::TableNextRow();
    gui_debug_grid_label("V TOTAL");
    ImGui::TextColored(white, "%u ROWS + %u", r[k_mc6845_vertical_total] + 1, r[k_mc6845_vertical_adjust]);
    gui_debug_grid_label("V DISPLAY");
    ImGui::TextColored(white, "%u ROWS", r[k_mc6845_vertical_displayed]);
    gui_debug_grid_label("V SYNC");
    ImGui::TextColored(white, "ROW %u", r[k_mc6845_vertical_sync]);

    ImGui::TableNextRow();
    gui_debug_grid_label("ROW");
    ImGui::TextColored(white, "%u LINES", r[k_mc6845_max_scan] + 1);
    gui_debug_grid_label("START");
    ImGui::TextColored(white, "$%04X", mc6845->GetStartAddress());
    gui_debug_grid_label("CURSOR");
    ImGui::TextColored(white, "$%04X", mc6845->GetCursorAddress());

    ImGui::TableNextRow();
    gui_debug_grid_label("SCANS");
    ImGui::TextColored(white, "%u-%u %s", r[k_mc6845_cursor_start] & 0x1F, r[k_mc6845_cursor_end],
        k_cursor_modes[(r[k_mc6845_cursor_start] >> 5) & 0x03]);

    ImGui::EndTable();
}

static void draw_cga_registers(Video* video)
{
    Video::Video_State* state = video->GetState();
    u8 mode = state->cga_mode;
    u8 color = state->cga_color;

    ImGui::NewLine(); ImGui::TextColored(cyan, "CGA MODE $%02X, COLOR $%02X", mode, color); ImGui::Separator();

    if (!ImGui::BeginTable("##cga_registers", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("80 COLUMNS");
    draw_flag((mode & 0x01) != 0);
    gui_debug_grid_label("GRAPHICS");
    draw_flag((mode & 0x02) != 0);
    gui_debug_grid_label("640X200");
    draw_flag((mode & 0x10) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("B&W");
    draw_flag((mode & 0x04) != 0);
    gui_debug_grid_label("BLINK");
    draw_flag((mode & 0x20) != 0);
    gui_debug_grid_label("INTENSE");
    draw_flag((color & 0x10) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("COLOR");
    ImGui::ColorButton("##cga_color", to_imgui_color(video->GetCGAColor(color & 0x0F)), ImGuiColorEditFlags_NoTooltip |
        ImGuiColorEditFlags_NoDragDrop, ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()));
    gui_debug_grid_label("PALETTE");
    ImGui::TextColored(white, "%u", (color >> 5) & 0x01);

    ImGui::EndTable();
}

static void draw_hercules_registers(Video* video)
{
    Video::Video_State* state = video->GetState();
    u8 mode = state->hercules_mode;
    u8 config = state->hercules_config;

    ImGui::NewLine(); ImGui::TextColored(cyan, "HERCULES MODE $%02X, CONFIG $%02X", mode, config); ImGui::Separator();

    if (!ImGui::BeginTable("##hercules_registers", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("GRAPHICS");
    draw_flag((mode & 0x02) != 0);
    gui_debug_grid_label("BLINK");
    draw_flag((mode & 0x20) != 0);
    gui_debug_grid_label("PAGE");
    ImGui::TextColored(white, "%u", mode >> 7);

    ImGui::TableNextRow();
    gui_debug_grid_label("ALLOW GFX");
    draw_flag((config & 0x01) != 0);
    gui_debug_grid_label("UPPER PAGE");
    draw_flag((config & 0x02) != 0);

    ImGui::EndTable();
}

static void draw_cirrus(Video* video, bool present)
{
    Video::Video_State* state = video->GetState();
    u8 extended = state->sequencer[k_video_sr_extended];
    u32 aperture = video->GetApertureBase();
    int selected = (state->misc >> 2) & 0x03;

    ImGui::TextColored(cyan, "%s", present ? "CIRRUS" : "NO CIRRUS"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_cirrus", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("EXTENSIONS");
    ImGui::TextColored(video->IsUnlocked() ? green : gray, "%s", video->IsUnlocked() ? "UNLOCKED" : "LOCKED");
    gui_debug_grid_label("EXT MODE");
    draw_flag(video->IsExtendedMode());
    gui_debug_grid_label("SR07");
    ImGui::TextColored(white, "$%02X", extended);

    ImGui::TableNextRow();
    gui_debug_grid_label("PIXEL PATH");
    ImGui::TextColored(white, "%u", (extended >> 1) & 0x07);
    gui_debug_grid_label("APERTURE");

    if (aperture != 0)
        ImGui::TextColored(white, "$%08X", aperture);
    else
        ImGui::TextColored(gray, "OFF");

    gui_debug_grid_label("APERT MB");
    ImGui::TextColored(white, "%u", extended >> 4);

    for (int i = 0; i < 4; i++)
    {
        char name[16];
        snprintf(name, sizeof(name), "VCLK%d", i);

        if ((i % 3) == 0)
            ImGui::TableNextRow();

        gui_debug_grid_label(name);
        ImGui::TextColored(selected == i ? orange : white, "%.3f MHz", video->GetVideoClock(i) / 1000000.0);
    }

    gui_debug_grid_label("BANK 0");
    ImGui::TextColored(white, "$%05X", video->GetBankOffset(0));
    gui_debug_grid_label("BANK 1");
    ImGui::TextColored(video->IsDualPage() ? white : gray, "$%05X", video->GetBankOffset(1));

    ImGui::TableNextRow();
    gui_debug_grid_label("DUAL PAGE");
    draw_flag(video->IsDualPage());
    gui_debug_grid_label("WIDE COUNT");
    draw_flag(video->GetCounterMask() != 0xFFFF);
    gui_debug_grid_label("HIDDEN DAC");
    ImGui::TextColored(white, "$%02X", state->hidden_dac);

    ImGui::TableNextRow();
    gui_debug_grid_label("EXT OFFSET");
    ImGui::TextColored(white, "%u (%u B)", video->GetOffsetRegister(), video->GetOffsetRegister() * 8);
    gui_debug_grid_label("FORMAT");
    ImGui::TextColored(blue, "%s", k_debug_extended_format_names[video->GetExtendedFormat()]);
    gui_debug_grid_label("EXT START");
    ImGui::TextColored(white, "$%05X", video->GetStartAddress());

    ImGui::EndTable();
}

static void draw_cirrus_blt(Video* video)
{
    Video::Video_State* state = video->GetState();
    const u8* graphics = state->graphics;
    u8 status = graphics[k_video_gr_blt_status];
    bool waiting = video->IsBltWaiting();

    ImGui::NewLine(); ImGui::TextColored(cyan, "BITBLT"); ImGui::Separator();

    if (!ImGui::BeginTable("##vga_cirrus_blt", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_video_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("STATE");

    if (waiting)
        ImGui::TextColored(yellow, "WAITING CPU");
    else if ((status & 0x01) != 0)
        ImGui::TextColored(orange, "BUSY");
    else
        ImGui::TextColored(gray, "IDLE");

    gui_debug_grid_label("GR31");
    ImGui::TextColored(white, "$%02X", status);
    gui_debug_grid_label("MODE");
    ImGui::TextColored(white, "$%02X", graphics[k_video_gr_blt_mode]);

    ImGui::TableNextRow();
    gui_debug_grid_label("ROP");
    ImGui::TextColored(white, "$%02X", graphics[k_video_gr_blt_rop]);
    gui_debug_grid_label("SIZE");
    ImGui::TextColored(white, "%ux%u", video->GetBltWidth(), video->GetBltHeight());
    gui_debug_grid_label("PIXEL");
    ImGui::TextColored(white, "%u BYTES", video->GetBltPixelBytes());

    ImGui::TableNextRow();
    gui_debug_grid_label("SOURCE");
    ImGui::TextColored(white, "$%06X", video->GetBltAddress(k_video_gr_blt_src));
    gui_debug_grid_label("SRC PITCH");
    ImGui::TextColored(white, "%u", video->GetBltPitch(k_video_gr_blt_src_pitch));
    gui_debug_grid_label("LINE");
    ImGui::TextColored(waiting ? white : gray, "%u", state->blt_line);

    ImGui::TableNextRow();
    gui_debug_grid_label("DEST");
    ImGui::TextColored(white, "$%06X", video->GetBltAddress(k_video_gr_blt_dst));
    gui_debug_grid_label("DST PITCH");
    ImGui::TextColored(white, "%u", video->GetBltPitch(k_video_gr_blt_dst_pitch));
    gui_debug_grid_label("BYTES FED");
    ImGui::TextColored(waiting ? white : gray, "%u/%u", state->blt_fed, state->blt_count);

    ImGui::TableNextRow();
    gui_debug_grid_label("STARTED");
    ImGui::TextColored(white, "%u", video->GetBltCount());
    gui_debug_grid_label("HANDLERS");
    draw_flag(video->IsBltMapped());
    gui_debug_grid_label("REMAPS");
    ImGui::TextColored(white, "%u", video->GetBltFrameRemaps());

    ImGui::TableNextRow();
    gui_debug_grid_label("FRAME COPY");
    ImGui::TextColored(white, "%u", video->GetBltFrameCount(Video::VIDEO_BLT_SCREEN));
    gui_debug_grid_label("FRAME PAT");
    ImGui::TextColored(white, "%u", video->GetBltFrameCount(Video::VIDEO_BLT_PATTERN));
    gui_debug_grid_label("FRAME EXP");
    ImGui::TextColored(white, "%u", video->GetBltFrameCount(Video::VIDEO_BLT_EXPAND));

    ImGui::TableNextRow();
    gui_debug_grid_label("FRAME CPU");
    ImGui::TextColored(white, "%u", video->GetBltFrameCount(Video::VIDEO_BLT_SYSTEM));

    ImGui::EndTable();
}

static void draw_cirrus_cursor(Video* video)
{
    static const int k_widths[4] = { 10, 12, 10, 11 };
    Video::Video_State* state = video->GetState();
    u8 attributes = state->sequencer[k_video_sr_cursor_attributes];
    u32 size = video->GetCursorSize();
    u32 base = video->GetCursorPatternAddress();
    u32 mask = video->GetVRAMSize() - 1;
    bool present = video->IsCirrus();

    ImGui::NewLine(); ImGui::TextColored(cyan, "HARDWARE CURSOR"); ImGui::Separator();

    if (ImGui::BeginTable("##vga_cirrus_cursor", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
    {
        gui_debug_fixed_columns(k_widths, 4);

        ImGui::TableNextRow();
        gui_debug_grid_label("ENABLED");
        draw_flag((attributes & 0x01) != 0);
        gui_debug_grid_label("SIZE");
        ImGui::TextColored(white, "%ux%u", size, size);

        ImGui::TableNextRow();
        gui_debug_grid_label("X");
        ImGui::TextColored(white, "%u", state->cursor_x);
        gui_debug_grid_label("Y");
        ImGui::TextColored(white, "%u", state->cursor_y);

        ImGui::TableNextRow();
        gui_debug_grid_label("PATTERN");
        ImGui::TextColored(white, "$%06X", base);
        gui_debug_grid_label("COLORS");

        for (int i = 0; i < 2; i++)
        {
            char id[16];
            snprintf(id, sizeof(id), "##cursor_color%d", i);

            if (i != 0)
                ImGui::SameLine();

            ImGui::ColorButton(id, to_imgui_color(video->GetCursorColor(i)), ImGuiColorEditFlags_NoTooltip |
                ImGuiColorEditFlags_NoDragDrop, ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()));
        }

        ImGui::EndTable();
    }

    ImGui::SameLine(0.0f, 16.0f);

    float scale = size == 64 ? 2.0f : 4.0f;
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImU32 empty = ImGui::GetColorU32(ImVec4(0.15f, 0.15f, 0.15f, 1.0f));
    ImU32 checker[2] = { ImGui::GetColorU32(IM_COL32(0x90, 0x90, 0x90, 0xFF)),
        ImGui::GetColorU32(IM_COL32(0x60, 0x60, 0x60, 0xFF)) };
    ImU32 invert = ImGui::GetColorU32(ImVec4(1.0f, 0.0f, 1.0f, 1.0f));
    ImU32 color0 = ImGui::GetColorU32(to_imgui_color(video->GetCursorColor(0)));
    ImU32 color1 = ImGui::GetColorU32(to_imgui_color(video->GetCursorColor(1)));

    for (u32 line = 0; line < size; line++)
    {
        u32 plane0 = size == 64 ? base + (line * 16) : base + (line * 4);
        u32 plane1 = size == 64 ? plane0 + 8 : plane0 + 128;

        for (u32 pixel = 0; pixel < size; pixel++)
        {
            u8 bit = (u8)(0x80 >> (pixel & 0x07));
            bool b0 = (state->vram[(plane0 + (pixel >> 3)) & mask] & bit) != 0;
            bool b1 = (state->vram[(plane1 + (pixel >> 3)) & mask] & bit) != 0;
            ImU32 transparent = checker[((pixel >> 2) + (line >> 2)) & 1];
            ImU32 color = !present ? empty : b0 && b1 ? color1 : (b1 ? color0 : (b0 ? invert : transparent));
            ImVec2 p0(origin.x + (pixel * scale), origin.y + (line * scale));
            draw_list->AddRectFilled(p0, ImVec2(p0.x + scale, p0.y + scale), color);
        }
    }

    ImGui::Dummy(ImVec2(size * scale, size * scale));
}

static void draw_palette_indices(void)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();

    for (int i = 0; i < 16; i++)
    {
        ImGui::TableNextColumn();
        ImGui::TextColored(orange, " %X", i);
    }
}

static void draw_color(int index, u32 color, const u8* components)
{
    float size = ImGui::GetFrameHeight();

    ImGui::PushID(index);
    ImGui::ColorButton("##color", to_imgui_color(color), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
        ImVec2(size, size));

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::TextColored(cyan, "INDEX $%02X", index);

        if (IsValidPointer(components))
            ImGui::Text("R $%02X  G $%02X  B $%02X", components[0], components[1], components[2]);

        ImGui::Text("RGB888 #%06X", color & 0xFFFFFF);
        ImGui::EndTooltip();
    }

    ImGui::PopID();
}

static ImVec4 to_imgui_color(u32 color)
{
    return ImVec4(((color >> 16) & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.0f, (color & 0xFF) / 255.0f, 1.0f);
}

void gui_debug_window_voodoo(void)
{
    static const int k_widths[6] = { 11, 17, 11, 12, 11, 12 };
    static const int k_triangle_widths[4] = { 11, 23, 11, 19 };
    static const char* const k_board[12] =
    {
        "INITENABLE", "WINDOW", "OUTPUT", "FLAGS", "STATUS", "PCI CMD", "BUFFERS", "SWAPS", "FRAMES", "BUSY", "FIFO",
        "THREAD"
    };
    static const char* const k_video[18] =
    {
        "RUNNING", "SIZE", "TOTAL", "PIXEL CLK", "GRAPH CLK", "DAC CLK", "REFRESH", "ROW PIXELS", "ROWS", "fbiInit0",
        "fbiInit1", "fbiInit2", "fbiInit3", "fbiInit4", "backPorch", "hSync", "vSync", "videoDim"
    };
    static const char* const k_counters[5] = { "PIXELS IN", "PIXELS OUT", "Z FAIL", "CHROMA FAIL", "A FAIL" };
    static const char* const k_triangle[5] = { "VERTEX A", "VERTEX B", "VERTEX C", "W START", "RGBA START" };
    static const char* const k_voodoo2[18] =
    {
        "fbiInit5", "fbiInit6", "fbiInit7", "CMDFIFO", "READ", "DEPTH", "HOLES", "PACKET", "WORDS", "intrCtrl", "IRQ",
        "SWAP HIST", "sSetupMode", "TRIANGLES", "AUX BUFFER", "bltCommand", "bltDstXY", "bltSize"
    };

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(180, 120), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(583, 583), ImGuiCond_FirstUseEver);
    ImGui::Begin("Voodoo", &config_debug.show_voodoo);

    ImGui::PushFont(gui_default_font);

    Voodoo* voodoo = get_voodoo();

    ImGui::BeginDisabled(!IsValidPointer(voodoo));
    ImGui::TextColored(cyan, "%s", IsValidPointer(voodoo) ? "BOARD" : "NO VOODOO"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_board", k_board, 12, 3, k_widths, voodoo, draw_voodoo_board_value);
    ImGui::NewLine(); ImGui::TextColored(cyan, "VIDEO AND CLOCKS"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_video", k_video, 18, 3, k_widths, voodoo, draw_voodoo_video_value);
    ImGui::NewLine(); ImGui::TextColored(cyan, "COUNTERS"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_counters", k_counters, 5, 3, k_widths, voodoo, draw_voodoo_counter_value);
    ImGui::NewLine(); ImGui::TextColored(cyan, "LAST TRIANGLE"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_triangle", k_triangle, 5, 2, k_triangle_widths, voodoo, draw_voodoo_triangle_value);
    ImGui::EndDisabled();

    Voodoo* voodoo2 = IsValidPointer(voodoo) && (voodoo->GetModel() == GDOX_VOODOO_2) ? voodoo : NULL;

    ImGui::BeginDisabled(!IsValidPointer(voodoo2));
    ImGui::NewLine(); ImGui::TextColored(cyan, "VOODOO2"); ImGui::Separator();
    draw_voodoo_grid("##voodoo2", k_voodoo2, 18, 3, k_widths, voodoo2, draw_voodoo2_value);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_voodoo_pipeline(void)
{
    static const int k_widths[2] = { 13, 52 };
    static const char* const k_fbi[10] =
    {
        "fbzColorPath", "fbzMode", "depth", "alphaMode", "blend", "fogMode", "lfbMode", "clip", "colors", "keys"
    };
    static const char* const k_trex[5] = { "textureMode", "tLOD", "tDetail", "texBaseAddr", "trexInit" };

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(194, 134), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(456, 465), ImGuiCond_FirstUseEver);
    ImGui::Begin("Voodoo Pipeline", &config_debug.show_voodoo_pipeline);

    ImGui::PushFont(gui_default_font);

    Voodoo* voodoo = get_voodoo();

    ImGui::BeginDisabled(!IsValidPointer(voodoo));
    ImGui::TextColored(cyan, "%s", IsValidPointer(voodoo) ? "FBI" : "NO VOODOO"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_fbi", k_fbi, 10, 1, k_widths, voodoo, draw_voodoo_fbi_value);
    ImGui::NewLine(); ImGui::TextColored(cyan, "TREX"); ImGui::Separator();
    draw_voodoo_grid("##voodoo_trex", k_trex, 5, 1, k_widths, voodoo, draw_voodoo_trex_value);
    ImGui::EndDisabled();

    Voodoo* voodoo2 = IsValidPointer(voodoo) && (voodoo->GetModel() == GDOX_VOODOO_2) ? voodoo : NULL;

    ImGui::BeginDisabled(!IsValidPointer(voodoo2));
    ImGui::NewLine(); ImGui::TextColored(cyan, "TREX 1"); ImGui::Separator();
    draw_voodoo_grid("##voodoo2_trex", k_trex, 5, 1, k_widths, voodoo2, draw_voodoo2_trex_value);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_voodoo_buffers(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(208, 148), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(542, 486), ImGuiCond_FirstUseEver);
    ImGui::Begin("Voodoo Buffers", &config_debug.show_voodoo_buffers);

    Voodoo* voodoo = get_voodoo();
    bool ready = IsValidPointer(voodoo) && emu_is_powered_on() && (emu_debug_voodoo_width > 0) &&
        (emu_debug_voodoo_height > 0);

    ImGui::BeginDisabled(!IsValidPointer(voodoo));
    ImGui::PushItemWidth(100.0f);
    ImGui::Combo("Buffer##voodoo_buffer", &config_debug.voodoo_buffer, "Front\0Back\0Aux\0");
    ImGui::SameLine();
    ImGui::Combo("Zoom##voodoo_zoom", &config_debug.voodoo_zoom, "1x\0" "2x\0");
    ImGui::PopItemWidth();
    ImGui::Separator();

    if (ready)
    {
        ImGui::TextColored(violet, "BUFFER %d", emu_debug_voodoo_buffer); ImGui::SameLine();
        ImGui::TextColored(white, "%dx%d at $%06X", emu_debug_voodoo_width, emu_debug_voodoo_height,
            voodoo->GetBufferBase(emu_debug_voodoo_buffer) * 2);
    }
    else
    {
        ImGui::TextColored(violet, "%s", IsValidPointer(voodoo) ? "BUFFER" : "NO VOODOO"); ImGui::SameLine();
        ImGui::TextColored(gray, "--");
    }

    ImGui::BeginChild("##voodoo_image", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    if (ready)
    {
        float zoom = config_debug.voodoo_zoom == 1 ? 2.0f : 1.0f;
        ImVec2 size((float)emu_debug_voodoo_width * zoom, (float)emu_debug_voodoo_height * zoom);
        ImVec2 uv((float)emu_debug_voodoo_width / EMU_DEBUG_FRAMEBUFFER_WIDTH,
            (float)emu_debug_voodoo_height / EMU_DEBUG_FRAMEBUFFER_HEIGHT);
        ImGui::Image((ImTextureID)(intptr_t)ogl_renderer_emu_debug_voodoo, size, ImVec2(0, 0), uv);
    }

    ImGui::EndChild();
    ImGui::EndDisabled();

    ImGui::End();
    ImGui::PopStyleVar();
}

static Voodoo* get_voodoo(void)
{
    Video* video = emu_get_core()->GetVideo();

    if (!video->HasVoodoo() || !IsValidPointer(video->GetVoodoo()))
        return NULL;

    video->GetVoodoo()->SyncRender();
    return video->GetVoodoo();
}

static void draw_voodoo_grid(const char* id, const char* const* labels, int count, int pairs, const int* widths,
    Voodoo* voodoo, VoodooValueCallback draw_value)
{
    if (!ImGui::BeginTable(id, pairs * 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(widths, pairs * 2);

    for (int i = 0; i < count; i++)
    {
        if ((i % pairs) == 0)
            ImGui::TableNextRow();

        gui_debug_grid_label(labels[i]);

        if (IsValidPointer(voodoo))
            draw_value(voodoo, i);
        else
            ImGui::TextColored(gray, "--");
    }

    ImGui::EndTable();
}

static void draw_voodoo_flag(const char* label, bool on, const ImVec4& color)
{
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
    ImGui::TextColored(on ? color : gray, "%s", label);
}

static void draw_voodoo_board_value(Voodoo* voodoo, int index)
{
    const Voodoo::Voodoo_State* state = voodoo->GetState();
    const u32* regs = state->regs;
    u64 clocks = emu_get_core()->GetScheduler()->GetClocks();
    u32 status = voodoo->GetStatus(clocks);
    u64 busy = voodoo->GetBusyClocks();

    switch (index)
    {
        case 0:
            ImGui::TextColored(white, "$%02X", state->init_enable);
            draw_voodoo_flag("INIT", (state->init_enable & k_voodoo_enable_init_writes) != 0, green);
            draw_voodoo_flag("FIFO", (state->init_enable & k_voodoo_enable_fifo_writes) != 0, green);
            draw_voodoo_flag("DAC", (state->init_enable & k_voodoo_enable_dac_read) != 0, yellow);
            break;
        case 1:
            ImGui::TextColored(white, "$%08X", state->pci_base);
            break;
        case 2:
            ImGui::TextColored(voodoo->IsDisplayed() ? green : gray, "%s", voodoo->IsDisplayed() ? "VOODOO" : "VGA");
            break;
        case 3:
            ImGui::TextColored((status & k_voodoo_status_vretrace) == 0 ? yellow : gray, "VRT");
            draw_voodoo_flag("FBI", (status & k_voodoo_status_fbi_busy) != 0, orange);
            draw_voodoo_flag("TREX", (status & k_voodoo_status_trex_busy) != 0, orange);
            draw_voodoo_flag("BUSY", (status & k_voodoo_status_busy) != 0, orange);
            break;
        case 4:
            ImGui::TextColored(white, "$%08X", status);
            break;
        case 5:
            ImGui::TextColored(white, "$%02X", state->pci_command);
            draw_voodoo_flag("MEM", (state->pci_command & 0x02) != 0, green);
            break;
        case 6:
            ImGui::TextColored(white, "FRONT %u BACK %u", state->front_buffer, state->back_buffer);
            break;
        case 7:
            ImGui::TextColored(white, "%u", state->swaps_pending);
            draw_voodoo_flag("WAITING", state->swap_waiting, yellow);
            break;
        case 8:
            ImGui::TextColored(white, "%u", state->frame_count);
            break;
        case 9:
            ImGui::TextColored(busy > clocks ? orange : gray, "%llu clk",
                (unsigned long long)(busy > clocks ? busy - clocks : 0));
            break;
        case 10:
            ImGui::TextColored(white, "%u", voodoo->GetQueueCount());
            draw_voodoo_flag("MEMORY", (regs[k_voodoo_fbi_init0] & k_voodoo_init0_mem_fifo) != 0, green);
            break;
        default:
            draw_flag(voodoo->IsThreaded());
            break;
    }
}

static void draw_voodoo_video_value(Voodoo* voodoo, int index)
{
    static const int k_registers[9] =
    {
        k_voodoo_fbi_init0, k_voodoo_fbi_init1, k_voodoo_fbi_init2, k_voodoo_fbi_init3, k_voodoo_fbi_init4,
        k_voodoo_back_porch, k_voodoo_h_sync, k_voodoo_v_sync, k_voodoo_video_dimensions
    };
    const Voodoo::Voodoo_Video* timing = voodoo->GetVideo();

    switch (index)
    {
        case 0:
            draw_flag(timing->running);
            break;
        case 1:
            ImGui::TextColored(white, "%ux%u", timing->width, timing->height);
            break;
        case 2:
            ImGui::TextColored(white, "%ux%u", timing->h_total, timing->v_total);
            break;
        case 3:
            ImGui::TextColored(orange, "%.3f MHz", timing->clock / 1000000.0);
            break;
        case 4:
            ImGui::TextColored(orange, "%.3f MHz", voodoo->GetFbiClock() / 1000000.0);
            break;
        case 5:
            ImGui::TextColored(orange, "%.3f MHz", voodoo->GetDac()->GetVideoClock() / 1000000.0);
            break;
        case 6:
            if (timing->running)
                ImGui::TextColored(orange, "%.2f Hz", 1000.0f / voodoo->GetFrameTime());
            else
                ImGui::TextColored(gray, "--");

            break;
        case 7:
            ImGui::TextColored(white, "%u", voodoo->GetRowPixels());
            break;
        case 8:
            ImGui::TextColored(white, "%u", voodoo->GetBufferRows());
            break;
        default:
            ImGui::TextColored(white, "$%08X", voodoo->GetState()->regs[k_registers[index - 9]]);
            break;
    }
}

static void draw_voodoo_counter_value(Voodoo* voodoo, int index)
{
    static const int k_counters[5] = { 0, 4, 2, 1, 3 };
    ImGui::TextColored(white, "%u", voodoo->GetState()->counters[k_counters[index]] & 0xFFFFFF);
}

static void draw_voodoo_triangle_value(Voodoo* voodoo, int index)
{
    const Voodoo::Voodoo_State* state = voodoo->GetState();
    const s32* v = state->params.vertex;

    if (index < 3)
        ImGui::TextColored(white, "%.4f, %.4f", v[index * 2] / 16.0, v[index * 2 + 1] / 16.0);
    else if (index == 3)
        ImGui::TextColored(white, "%.6f", (double)state->params.start_w / 4294967296.0);
    else
        ImGui::TextColored(white, "%.1f %.1f %.1f %.1f", (s32)state->params.start[0] / 4096.0,
            (s32)state->params.start[1] / 4096.0, (s32)state->params.start[2] / 4096.0,
            (s32)state->params.start[3] / 4096.0);
}

static void draw_voodoo_fbi_value(Voodoo* voodoo, int index)
{
    const u32* regs = voodoo->GetState()->regs;
    u32 path = regs[k_voodoo_fbz_color_path];
    u32 fbz = regs[k_voodoo_fbz_mode];
    u32 alpha = regs[k_voodoo_alpha_mode];
    u32 fog = regs[k_voodoo_fog_mode];
    u32 lfb = regs[k_voodoo_lfb_mode];
    float space = ImGui::CalcTextSize(" ").x;

    switch (index)
    {
        case 0:
            ImGui::TextColored(white, "$%07X", path); ImGui::SameLine(0.0f, space);
            ImGui::TextColored(blue, "RGB %s A %s", k_voodoo_rgb_select[path & 0x03],
                k_voodoo_rgb_select[(path >> 2) & 0x03]);
            draw_voodoo_flag("TEX", (path & k_voodoo_fbz_cp_texture) != 0, green);
            draw_voodoo_flag("SUBPIX", (path & k_voodoo_fbz_cp_param_adjust) != 0, green);
            break;
        case 1:
            ImGui::TextColored(white, "$%06X", fbz);
            draw_voodoo_flag("CLIP", (fbz & k_voodoo_fbz_clip) != 0, green);
            draw_voodoo_flag("CHROMA", (fbz & k_voodoo_fbz_chroma) != 0, green);
            draw_voodoo_flag("STIPPLE", (fbz & k_voodoo_fbz_stipple) != 0, green);
            draw_voodoo_flag((fbz & k_voodoo_fbz_dither_2x2) != 0 ? "DITHER2" : "DITHER4", (fbz & k_voodoo_fbz_dither) != 0,
                green);
            draw_voodoo_flag("RGB", (fbz & k_voodoo_fbz_rgb_write) != 0, green);
            draw_voodoo_flag("AUX", (fbz & k_voodoo_fbz_aux_write) != 0, green);
            break;
        case 2:
            ImGui::TextColored((fbz & k_voodoo_fbz_depth) != 0 ? green : gray, "%s %s",
                (fbz & k_voodoo_fbz_wbuffer) != 0 ? "W" : "Z", k_voodoo_functions[(fbz >> 5) & 0x07]);
            draw_voodoo_flag("BIAS", (fbz & k_voodoo_fbz_depth_bias) != 0, green);
            draw_voodoo_flag("ALPHA PLANES", (fbz & k_voodoo_fbz_alpha_planes) != 0, green);
            draw_voodoo_flag("Y FLIP", (fbz & k_voodoo_fbz_y_origin) != 0, green);
            ImGui::SameLine(0.0f, space);
            ImGui::TextColored(white, "DRAW %s", ((fbz >> 14) & 0x03) == 0 ? "FRONT" : ((fbz >> 14) & 0x03) == 1 ?
                "BACK" : "NONE");
            break;
        case 3:
            ImGui::TextColored(white, "$%08X", alpha); ImGui::SameLine(0.0f, space);
            ImGui::TextColored((alpha & k_voodoo_alpha_test) != 0 ? green : gray, "TEST %s $%02X",
                k_voodoo_functions[(alpha >> 1) & 0x07], alpha >> 24);
            break;
        case 4:
            ImGui::TextColored((alpha & k_voodoo_alpha_blend) != 0 ? green : gray, "RGB %s %s  A %s %s",
                k_voodoo_blend[(alpha >> 8) & 0x0F], k_voodoo_blend[(alpha >> 12) & 0x0F],
                k_voodoo_blend[(alpha >> 16) & 0x0F], k_voodoo_blend[(alpha >> 20) & 0x0F]);
            break;
        case 5:
            ImGui::TextColored(white, "$%02X", fog);
            draw_voodoo_flag("FOG", (fog & 0x01) != 0, green);
            ImGui::SameLine(0.0f, space);
            ImGui::TextColored(white, "%s", (fog & 0x10) != 0 ? "Z" : (fog & 0x08) != 0 ? "ALPHA" : "TABLE");
            break;
        case 6:
            ImGui::TextColored(white, "$%05X", lfb); ImGui::SameLine(0.0f, space);
            ImGui::TextColored(white, "FORMAT %u WRITE %s READ %s", lfb & 0x0F, ((lfb >> 4) & 0x03) == 0 ? "FRONT" : "BACK",
                ((lfb >> 6) & 0x03) == 0 ? "FRONT" : ((lfb >> 6) & 0x03) == 1 ? "BACK" : "AUX");
            draw_voodoo_flag("PIPELINE", (lfb & k_voodoo_lfb_pipeline) != 0, green);
            break;
        case 7:
            ImGui::TextColored(white, "X %u-%u Y %u-%u", (regs[k_voodoo_clip_left_right] >> 16) & 0x3FF,
                regs[k_voodoo_clip_left_right] & 0x3FF, (regs[k_voodoo_clip_low_y_high_y] >> 16) & 0x3FF,
                regs[k_voodoo_clip_low_y_high_y] & 0x3FF);
            break;
        case 8:
            ImGui::TextColored(white, "C0 $%08X C1 $%08X ZA $%08X", regs[k_voodoo_color0], regs[k_voodoo_color1],
                regs[k_voodoo_za_color]);
            break;
        default:
            ImGui::TextColored(white, "CHROMA $%06X FOG $%06X STIPPLE $%08X", regs[k_voodoo_chroma_key] & 0xFFFFFF,
                regs[k_voodoo_fog_color] & 0xFFFFFF, regs[k_voodoo_stipple]);
            break;
    }
}

static void draw_voodoo2_value(Voodoo* voodoo, int index)
{
    static const int k_registers[18] =
    {
        k_voodoo_fbi_init5, k_voodoo_fbi_init6, k_voodoo_fbi_init7, -1, k_voodoo_cmd_fifo_read, -1, -1, -1, -1,
        k_voodoo_intr_ctrl, -1, -1, k_voodoo_setup_mode, -1, -1, k_voodoo_blt_command, k_voodoo_blt_dst_xy,
        k_voodoo_blt_size
    };
    const u32* regs = voodoo->GetState()->regs;
    const Voodoo::Voodoo_Extended* extended = voodoo->GetExtended();

    switch (index)
    {
        case 3:
            draw_flag(voodoo->IsCommandFifo());
            break;
        case 5:
            ImGui::TextColored(white, "%u", regs[k_voodoo_cmd_fifo_depth]);
            break;
        case 6:
            ImGui::TextColored(white, "%u", regs[k_voodoo_cmd_fifo_holes]);
            break;
        case 7:
            if (extended->packet.type == k_voodoo_packet_none)
                ImGui::TextColored(gray, "NONE");
            else
                ImGui::TextColored(yellow, "TYPE %u", extended->packet.type);
            break;
        case 8:
            ImGui::TextColored(white, "%u", extended->packet.remaining);
            break;
        case 10:
            ImGui::TextColored(extended->interrupt_active ? green : gray, "INTA#");
            break;
        case 11:
            ImGui::TextColored(white, "$%08X", extended->swap_history);
            break;
        case 13:
            ImGui::TextColored(white, "%u", extended->triangles_out);
            break;
        case 14:
            ImGui::TextColored(white, "%d", voodoo->GetAuxBuffer());
            break;
        default:
            ImGui::TextColored(white, "$%08X", regs[k_registers[index]]);
            break;
    }
}

static void draw_voodoo_trex_value(Voodoo* voodoo, int index)
{
    draw_trex_value(voodoo->GetTrex()->GetState(), index);
}

static void draw_voodoo2_trex_value(Voodoo* voodoo, int index)
{
    draw_trex_value(voodoo->GetTrex(1)->GetState(), index);
}

static void draw_trex_value(const VoodooTrex::VoodooTrex_State* trex, int index)
{
    u32 mode = trex->texture_mode;
    float space = ImGui::CalcTextSize(" ").x;

    switch (index)
    {
        case 0:
            ImGui::TextColored(white, "$%08X", mode); ImGui::SameLine(0.0f, space);
            ImGui::TextColored(blue, "%s", k_voodoo_formats[(mode >> 8) & 0x0F]);
            draw_voodoo_flag("PERSP", (mode & 0x01) != 0, green);
            draw_voodoo_flag("MIN", (mode & 0x02) != 0, green);
            draw_voodoo_flag("MAG", (mode & 0x04) != 0, green);
            draw_voodoo_flag("CLAMPS", (mode & 0x40) != 0, green);
            draw_voodoo_flag("CLAMPT", (mode & 0x80) != 0, green);
            break;
        case 1:
            ImGui::TextColored(white, "$%08X", trex->tlod); ImGui::SameLine(0.0f, space);
            ImGui::TextColored(white, "MIN %.2f MAX %.2f BIAS %.2f", (trex->tlod & 0x3F) / 4.0,
                ((trex->tlod >> 6) & 0x3F) / 4.0, (s8)(((trex->tlod >> 12) & 0x3F) << 2) / 16.0);
            break;
        case 2:
            ImGui::TextColored(white, "$%05X", trex->tdetail);
            break;
        case 3:
            ImGui::TextColored(white, "$%05X $%05X $%05X $%05X", trex->tex_base[0], trex->tex_base[1], trex->tex_base[2],
                trex->tex_base[3]);
            break;
        default:
            ImGui::TextColored(white, "$%08X $%08X", trex->trex_init[0], trex->trex_init[1]);
            break;
    }
}
