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

#define GUI_DEBUG_FRAMEBUFFERS_IMPORT
#include "gui_debug_framebuffers.h"

#include "imgui.h"
#include "geardox.h"
#include "video/video.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "../ogl_renderer.h"
#include "gui_debug_constants.h"
#include "gui_debug_memory.h"
#include "gui_debug_widgets.h"

static const float k_vram_viewer_zoom[3] = { 1.0f, 2.0f, 3.0f };
static const char k_vram_viewer_zoom_items[] = "1x\0" "2x\0" "3x\0";
static const char k_vram_viewer_linear_items[] = "Auto\0" "8 bpp\0" "15 bpp 5:5:5\0" "16 bpp 5:6:5\0" "24 bpp 8:8:8\0";

static void draw_controls(void);
static void draw_linear_controls(void);
static void draw_linear_tooltip(const Emu_Debug_Buffer_Info& info, int x, int y, u32 color);
static void draw_6845_tooltip(const Emu_Debug_Buffer_Info& info, int x, int y, u32 color);
static void draw_tooltip_color(u32 color);
static void draw_image(const Emu_Debug_Buffer_Info& info);
static void draw_visible_area(const Emu_Debug_Buffer_Info& info, ImVec2 position, float zoom);
static void goto_region(int region, u32 offset);

void gui_debug_window_vram_viewer(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(120, 240), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(690, 589), ImGuiCond_FirstUseEver);
    ImGui::Begin("VRAM Viewer", &config_debug.show_vram_viewer);

    Video* video = emu_get_core()->GetVideo();

    if (video->Uses6845())
    {
        if (ImGui::BeginTabBar("##vram_viewer_cga_tabs"))
        {
            if (ImGui::BeginTabItem(video->IsHercules() ? "HERCULES MEMORY" : "CGA MEMORY"))
            {
                draw_controls();
                ImGui::Separator();
                ImGui::PushFont(gui_default_font);
                draw_image(emu_debug_framebuffer_info);
                ImGui::PopFont();
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }
    else if (ImGui::BeginTabBar("##vram_viewer_tabs"))
    {
        static const char* const k_tabs[Emu_Debug_Buffer_Count] = { "PLANE 0", "PLANE 1", "PLANE 2", "PLANE 3", "PLANAR",
            "256 COLORS", "TEXT", "LINEAR" };

        for (int tab = 0; tab < Emu_Debug_Buffer_Count; tab++)
        {
            if (!ImGui::BeginTabItem(k_tabs[tab]))
                continue;

            if (config_debug.vram_viewer_tab != tab)
            {
                config_debug.vram_viewer_tab = tab;
                emu_debug_update();
            }

            draw_controls();
            ImGui::Separator();

            ImGui::PushFont(gui_default_font);
            draw_image(emu_debug_framebuffer_info);
            ImGui::PopFont();

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_controls(void)
{
    ImGuiStyle& style = ImGui::GetStyle();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Zoom"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("0x").x + ImGui::GetFrameHeight() + style.FramePadding.x * 2.0f);
    ImGui::Combo("##vram_viewer_zoom", &config_debug.vram_viewer_zoom, k_vram_viewer_zoom_items);

    bool mc6845 = emu_get_core()->GetVideo()->Uses6845();

    if (!mc6845 && config_debug.vram_viewer_tab == Emu_Debug_Buffer_Linear)
    {
        draw_linear_controls();
        return;
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(mc6845);
    ImGui::TextUnformatted(" Pitch"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("0000").x + (ImGui::GetFrameHeight() + style.ItemInnerSpacing.x) * 2.0f +
        style.FramePadding.x * 2.0f);

    if (ImGui::InputInt("##vram_viewer_pitch", &config_debug.vram_viewer_pitch, 2, 16))
    {
        config_debug.vram_viewer_pitch = CLAMP(config_debug.vram_viewer_pitch, 0, 512);
        emu_debug_update();
    }

    ImGui::EndDisabled();
    gui_debug_tooltip("CRTC addresses per row, 0 follows the offset register");

    ImGui::SameLine();
    ImGui::Checkbox("Show Visible Area", &config_debug.vram_viewer_show_window);
}

static void draw_linear_controls(void)
{
    ImGuiStyle& style = ImGui::GetStyle();
    const Emu_Debug_Buffer_Info& info = emu_debug_framebuffer_info;

    ImGui::SameLine();
    ImGui::TextUnformatted(" Format"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("15 bpp 5:5:5").x + ImGui::GetFrameHeight() + style.FramePadding.x * 2.0f);

    if (ImGui::Combo("##vram_viewer_linear_format", &config_debug.vram_viewer_linear_format, k_vram_viewer_linear_items))
        emu_debug_update();

    ImGui::SameLine();
    ImGui::TextUnformatted(" Pitch"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("00000").x + (ImGui::GetFrameHeight() + style.ItemInnerSpacing.x) * 2.0f +
        style.FramePadding.x * 2.0f);

    if (ImGui::InputInt("##vram_viewer_linear_pitch", &config_debug.vram_viewer_linear_pitch, 8, 128))
    {
        config_debug.vram_viewer_linear_pitch = CLAMP(config_debug.vram_viewer_linear_pitch, 0, 8192);
        emu_debug_update();
    }

    gui_debug_tooltip("Bytes per row, 0 follows the offset register");

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Start"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("00000000").x + (ImGui::GetFrameHeight() + style.ItemInnerSpacing.x) * 2.0f +
        style.FramePadding.x * 2.0f);

    ImGui::BeginDisabled(config_debug.vram_viewer_linear_auto_start);

    if (ImGui::InputInt("##vram_viewer_linear_start", &config_debug.vram_viewer_linear_start, 0x100, 0x10000,
        ImGuiInputTextFlags_CharsHexadecimal))
    {
        config_debug.vram_viewer_linear_start = CLAMP(config_debug.vram_viewer_linear_start, 0, 0xFFFFF);
        emu_debug_update();
    }

    ImGui::EndDisabled();
    ImGui::SameLine();

    if (ImGui::Checkbox("Auto", &config_debug.vram_viewer_linear_auto_start))
        emu_debug_update();

    gui_debug_tooltip("Follow the display start address");

    ImGui::SameLine();
    ImGui::Checkbox("Show Visible Area", &config_debug.vram_viewer_show_window);
    ImGui::TextColored(gray, "%d BYTES PER PIXEL, PITCH %d, START $%05X", info.bytes_per_pixel, info.pitch, info.start);
}

static void draw_image(const Emu_Debug_Buffer_Info& info)
{
    ImGui::BeginChild("##vram_viewer_image", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);

    if (info.width <= 0 || info.height <= 0)
    {
        ImGui::TextColored(gray, "NO DATA");
        ImGui::EndChild();
        return;
    }

    float zoom = k_vram_viewer_zoom[CLAMP(config_debug.vram_viewer_zoom, 0, 2)];
    ImVec2 position = ImGui::GetCursorScreenPos();
    ImVec2 size((float)info.width * zoom, (float)info.height * zoom);

    ImGui::Image((ImTextureID)(intptr_t)ogl_renderer_emu_debug_framebuffer, size, ImVec2(0, 0),
        ImVec2((float)info.width / EMU_DEBUG_FRAMEBUFFER_WIDTH, (float)info.height / EMU_DEBUG_FRAMEBUFFER_HEIGHT));

    if (config_debug.vram_viewer_show_window)
        draw_visible_area(info, position, zoom);

    if (ImGui::IsItemHovered())
    {
        ImVec2 mouse = ImGui::GetIO().MousePos;
        int x = CLAMP((int)((mouse.x - position.x) / zoom), 0, info.width - 1);
        int y = CLAMP((int)((mouse.y - position.y) / zoom), 0, info.height - 1);
        Video* video = emu_get_core()->GetVideo();

        if (video->Uses6845())
        {
            draw_6845_tooltip(info, x, y, ((u32*)emu_debug_framebuffer)[y * EMU_DEBUG_FRAMEBUFFER_WIDTH + x]);
            ImGui::EndChild();
            return;
        }

        if (config_debug.vram_viewer_tab == Emu_Debug_Buffer_Linear)
        {
            draw_linear_tooltip(info, x, y, ((u32*)emu_debug_framebuffer)[y * EMU_DEBUG_FRAMEBUFFER_WIDTH + x]);
            ImGui::EndChild();
            return;
        }

        u32 address = (u32)(y / info.cell_height) * (u32)info.pitch + (u32)(x / info.cell_width);
        bool plane_view = config_debug.vram_viewer_tab <= Emu_Debug_Buffer_Plane3;
        u32 offset = plane_view ? address & 0xFFFF : video->GetCRTCOffset(address, 0);
        int plane = plane_view ? config_debug.vram_viewer_tab :
            (config_debug.vram_viewer_tab == Emu_Debug_Buffer_256 ? x & 0x03 : 0);
        u32 color = ((u32*)emu_debug_framebuffer)[y * EMU_DEBUG_FRAMEBUFFER_WIDTH + x];

        ImGui::BeginTooltip();
        ImGui::TextColored(violet, "X,Y    "); ImGui::SameLine();
        ImGui::TextColored(white, "%d,%d", x, y);
        ImGui::TextColored(violet, "ADDRESS"); ImGui::SameLine();
        ImGui::TextColored(cyan, "$%04X", address & 0xFFFF);
        ImGui::TextColored(violet, "PLANE  "); ImGui::SameLine();
        ImGui::TextColored(cyan, "%d:$%04X", plane, offset);
        ImGui::TextColored(violet, "VALUE  "); ImGui::SameLine();
        ImGui::TextColored(white, "$%02X", video->PeekPlane(plane, offset));
        draw_tooltip_color(color);
        ImGui::EndTooltip();

        if (ImGui::IsMouseClicked(0))
            goto_region(GDOX_DEBUG_REGION_VGA_PLANE_0 + plane, offset);
    }

    ImGui::EndChild();
}

static void draw_linear_tooltip(const Emu_Debug_Buffer_Info& info, int x, int y, u32 color)
{
    const u8* vram = emu_get_core()->GetVideo()->GetState()->vram;
    u32 address = info.start + (u32)y * (u32)info.pitch + (u32)x * (u32)info.bytes_per_pixel;

    ImGui::BeginTooltip();
    ImGui::TextColored(violet, "X,Y    "); ImGui::SameLine();
    ImGui::TextColored(white, "%d,%d", x, y);
    ImGui::TextColored(violet, "ADDRESS"); ImGui::SameLine();
    ImGui::TextColored(cyan, "$%05X", address);
    ImGui::TextColored(violet, "VALUE  "); ImGui::SameLine();

    if (info.bytes_per_pixel == 1)
        ImGui::TextColored(white, "$%02X", vram[address]);
    else if (info.bytes_per_pixel == 2)
        ImGui::TextColored(white, "$%04X", vram[address] | (vram[address + 1] << 8));
    else
        ImGui::TextColored(white, "$%06X", vram[address] | (vram[address + 1] << 8) | (vram[address + 2] << 16));

    draw_tooltip_color(color);
    ImGui::EndTooltip();
}

static void draw_6845_tooltip(const Emu_Debug_Buffer_Info& info, int x, int y, u32 color)
{
    u32 offset = emu_debug_get_6845_offset(info, x, y);

    ImGui::BeginTooltip();
    ImGui::TextColored(violet, "X,Y    "); ImGui::SameLine();
    ImGui::TextColored(white, "%d,%d", x, y);
    ImGui::TextColored(violet, "ADDRESS"); ImGui::SameLine();
    ImGui::TextColored(cyan, "$%04X", offset);
    ImGui::TextColored(violet, "VALUE  "); ImGui::SameLine();
    ImGui::TextColored(white, "$%02X", emu_get_core()->GetVideo()->GetVRAM()[offset]);
    draw_tooltip_color(color);
    ImGui::EndTooltip();

    if (ImGui::IsMouseClicked(0))
        goto_region(GDOX_DEBUG_REGION_VRAM, offset);
}

static void draw_tooltip_color(u32 color)
{
    float swatch = ImGui::GetTextLineHeight();
    ImVec4 pixel = ImVec4((color & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.0f, ((color >> 16) & 0xFF) / 255.0f, 1.0f);

    ImGui::TextColored(violet, "COLOR  "); ImGui::SameLine();
    ImGui::ColorButton("##pixel", pixel, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
        ImVec2(swatch, swatch)); ImGui::SameLine();
    ImGui::TextColored(white, "#%02X%02X%02X", color & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF);
}

static void draw_visible_area(const Emu_Debug_Buffer_Info& info, ImVec2 position, float zoom)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImVec2 rect_min(position.x + info.window_x * zoom, position.y + info.window_y * zoom);
    ImVec2 rect_max(rect_min.x + info.window_width * zoom, rect_min.y + info.window_height * zoom);

    draw_list->PushClipRect(position, ImVec2(position.x + info.width * zoom, position.y + info.height * zoom), true);
    draw_list->AddRect(rect_min, rect_max, ImColor(yellow), 0.0f, 2.0f, ImDrawFlags_StrokeCenterBiased);
    draw_list->PopClipRect();
}

static void goto_region(int region, u32 offset)
{
    GDOX_Debug_Memory_Address target = debug_memory_address(GDOX_DEBUG_MEMORY_REGION, offset);
    target.region = region;
    gui_debug_memory_goto(target);
}
