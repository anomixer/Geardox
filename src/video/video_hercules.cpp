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

#include "video.h"
#include "mc6845.h"
#include "../common/trace_logger.h"
#include "../osd/osd_font.h"

static const int k_video_hercules_character_width = 9;
static const u32 k_video_hercules_character_rows = 14;
static const u32 k_video_hercules_underline_row = 12;

static const u32 k_video_hercules_colors[4] = { 0xFF000000, 0xFF555555, 0xFFAAAAAA, 0xFFFFFFFF };

u32 Video::GetHerculesColor(int level)
{
    return k_video_hercules_colors[level & 0x03];
}

u8 Video::ReadHerculesCallback(void* device, u32 offset)
{
    const Video* video = (const Video*)device;
    return video->IsHerculesMapped(offset) ? video->m_state.vram[offset] : 0xFF;
}

void Video::WriteHerculesCallback(void* device, u32 offset, u8 value)
{
    Video* video = (Video*)device;

    if (!video->IsHerculesMapped(offset))
        return;

    video->SynchronizeVRAM();
    video->m_state.vram[offset] = value;
}

u16 Video::ReadHercules16Callback(void* device, u32 offset)
{
    return (u16)(ReadHerculesCallback(device, offset) | (ReadHerculesCallback(device, offset + 1) << 8));
}

u32 Video::ReadHercules32Callback(void* device, u32 offset)
{
    return (u32)ReadHercules16Callback(device, offset) | ((u32)ReadHercules16Callback(device, offset + 2) << 16);
}

void Video::WriteHercules16Callback(void* device, u32 offset, u16 value)
{
    WriteHerculesCallback(device, offset, (u8)value);
    WriteHerculesCallback(device, offset + 1, (u8)(value >> 8));
}

void Video::WriteHercules32Callback(void* device, u32 offset, u32 value)
{
    WriteHercules16Callback(device, offset, (u16)value);
    WriteHercules16Callback(device, offset + 2, (u16)(value >> 16));
}

u8 Video::PeekHercules(u16 port, u64 clocks) const
{
    if (port < 0x3B8)
        return (port & 0x01) != 0 ? m_mc6845->ReadData() : 0xFF;

    return port == 0x3BA ? GetHerculesStatus(clocks) : 0xFF;
}

void Video::WriteHercules(u16 port, u8 value, u64 clocks)
{
    if (port < 0x3B8)
    {
        Write6845(port, value, clocks);
        return;
    }

    switch (port)
    {
        case 0x3B8:
            WriteHerculesMode(value, clocks);
            break;
        case 0x3BF:
            m_state.hercules_config = value & 0x03;
            WriteHerculesMode(m_state.hercules_mode, clocks);
            break;
        default:
            break;
    }
}

void Video::WriteHerculesMode(u8 value, u64 clocks)
{
    u8 config = m_state.hercules_config;
    value &= 0x28 | ((config & 0x01) != 0 ? 0x02 : 0x00) | ((config & 0x02) != 0 ? 0x80 : 0x00);

    if (value == m_state.hercules_mode)
        return;

    RenderLineToBeam(clocks);
    bool clock = ((value ^ m_state.hercules_mode) & 0x02) != 0;
    m_state.hercules_mode = value;

    if (clock)
        UpdateRunning(clocks);
}

u8 Video::GetHerculesStatus(u64 clocks) const
{
    if (!m_state.running)
        return 0x80;

    u32 line = GetBeamLine(clocks);
    u32 dot = GetBeamDot(clocks);
    u8 status = (line >= m_state.retrace_start && line < m_state.retrace_end) ? 0x00 : 0x80;

    if ((dot + m_state.frame_line_dots - m_state.frame_sync_start) % m_state.frame_line_dots < m_state.frame_sync_dots)
        status |= 0x01;

    if (line >= m_state.display_lines || line != m_state.event_line || dot >= m_state.frame_display_dots || IsScreenBlank())
        return status;

    bool lit = false;

    if (IsHerculesGraphics())
        lit = ((GetHerculesByte(dot >> 3) >> (7 - (dot & 0x07))) & 0x01) != 0;
    else
    {
        u8 foreground = 0;
        u8 background = 0;
        u32 bits = GetHerculesCell(dot / k_video_hercules_character_width, foreground, background);
        bool set = ((bits >> (8 - dot % k_video_hercules_character_width)) & 0x01) != 0;
        lit = ((set ? foreground : background) & 0x02) != 0;
    }

    return lit ? status | 0x08 : status;
}

void Video::UpdateHerculesGeometry()
{
    m_canvas_h_divider = 1;
    m_canvas_v_divider = 1;
    m_canvas_zoom = 1;
    m_render_width = (int)CLAMP(m_state.frame_display_dots, 1U, (u32)GDOX_MAX_FRAME_BUFFER_WIDTH);
    m_render_height = (int)CLAMP(m_state.display_lines, 1U, (u32)GDOX_MAX_FRAME_BUFFER_HEIGHT);
    m_canvas_width = m_render_width;
    m_canvas_height = m_render_height;
}

INLINE u8 Video::GetHerculesByte(u32 column) const
{
    u32 address = ((m_state.row_address + (column >> 1)) & 0x0FFF) << 1;
    u32 bank = (m_state.row_scan & 0x03) << 13;
    u32 page = (u32)(m_state.hercules_mode & 0x80) << 8;
    return m_state.vram[page | bank | address | (column & 0x01)];
}

INLINE bool Video::IsHerculesCursorOn() const
{
    switch (m_mc6845->GetRegister(k_mc6845_cursor_start) & 0x60)
    {
        case 0x20:
            return false;
        case 0x40:
            return GetCursorPhase();
        case 0x60:
            return !GetBlinkPhase();
        default:
            return true;
    }
}

INLINE u32 Video::GetHerculesCell(u32 column, u8& foreground, u8& background) const
{
    u32 address = (m_state.row_address + column) & 0x3FFF;
    u32 offset = (address & 0x07FF) << 1;
    u8 character = m_state.vram[offset];
    u8 attribute = m_state.vram[offset + 1];
    u32 row = m_state.row_scan & 0x0F;
    bool blink = (m_state.hercules_mode & 0x20) != 0;
    bool high = (attribute & 0x80) != 0;
    bool cursor = address == m_mc6845->GetCursorAddress() && m_mc6845->IsCursorRow(m_state.row_scan) &&
        IsHerculesCursorOn();
    u8 reverse = (attribute & 0x77) == 0x70 ? 0x02 : 0x00;
    u32 bits = 0;

    foreground = (reverse ^ 0x02) | ((attribute >> 3) & 0x01);
    background = reverse | (high && !blink ? 0x01 : 0x00);

    if (cursor && GetCursorPhase())
        return 0x1FF;

    if ((attribute & 0x77) == 0 || (blink && high && !cursor && GetBlinkPhase()))
        return 0;

    if ((attribute & 0x07) == 0x01 && row == k_video_hercules_underline_row)
        return 0x1FF;

    if (row < k_video_hercules_character_rows)
        bits = (u32)k_osd_font_14[(u32)character * k_video_hercules_character_rows + row] << 1;

    if ((character & 0xE0) == 0xC0)
        bits |= (bits >> 1) & 0x01;

    return bits;
}

void Video::RenderHercules(u32* destination, int x, int end)
{
    if (IsHerculesGraphics())
        RenderHerculesGraphics(destination, x, end);
    else
        RenderHerculesText(destination, x, end);
}

void Video::RenderHerculesText(u32* destination, int x, int end)
{
    int bit = x % k_video_hercules_character_width;
    u32 column = (u32)(x / k_video_hercules_character_width);

    while (x < end)
    {
        u8 foreground = 0;
        u8 background = 0;
        u32 bits = GetHerculesCell(column, foreground, background);
        int count = MIN(k_video_hercules_character_width - bit, end - x);

        for (int i = 0; i < count; i++)
            destination[x + i] = k_video_hercules_colors[((bits >> (8 - (bit + i))) & 0x01) != 0 ? foreground : background];

        x += count;
        bit = 0;
        column++;
    }
}

void Video::RenderHerculesGraphics(u32* destination, int x, int end)
{
    int bit = x & 0x07;
    u32 column = (u32)x >> 3;

    while (x < end)
    {
        u8 bits = GetHerculesByte(column);
        int count = MIN(8 - bit, end - x);

        for (int i = 0; i < count; i++)
            destination[x + i] = k_video_hercules_colors[((bits >> (7 - (bit + i))) & 0x01) != 0 ? 3 : 0];

        x += count;
        bit = 0;
        column++;
    }
}

void Video::TraceHerculesWrite(u16 port, u8 value, u64 clocks)
{
    if (port < 0x3B8)
    {
        if ((port & 0x01) != 0)
            TraceEvent(TRACE_VIDEO_CRTC, m_mc6845->GetIndex(), value, value, 0, 0, clocks);

        return;
    }

    if (port != 0x3B8 && port != 0x3BF)
        return;

    u8 reg = port == 0x3BF ? 1 : 0;
    u8 kept = reg != 0 ? m_state.hercules_config : m_state.hercules_mode;
    GDOX_Trace_Entry* entry = TraceEvent(TRACE_VIDEO_OUTPUT, reg, kept, value, TRACE_VIDEO_BANK_HERCULES, 0, clocks);

    if (IsValidPointer(entry) && kept != value)
        entry->flags |= TRACE_ENTRY_IGNORED;
}
