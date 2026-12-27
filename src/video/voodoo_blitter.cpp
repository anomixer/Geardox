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

#include "voodoo.h"
#include "video_color.h"
#include "../common/trace_logger.h"

static INLINE u32 swap_bytes(u32 value)
{
    return ((value >> 24) & 0xFF) | ((value >> 8) & 0xFF00) | ((value << 8) & 0xFF0000) | (value << 24);
}

static INLINE s32 sign_extend_12(u32 value)
{
    return (s32)((value & 0xFFF) ^ 0x800) - 0x800;
}

static INLINE bool is_in_range(u16 color, u32 range)
{
    u32 low = range & 0xFFFF;
    u32 high = range >> 16;
    u32 r = color >> 11;
    u32 g = (color >> 5) & 0x3F;
    u32 b = color & 0x1F;

    return (r >= (low >> 11)) && (r <= (high >> 11)) && (g >= ((low >> 5) & 0x3F)) && (g <= ((high >> 5) & 0x3F)) &&
        (b >= (low & 0x1F)) && (b <= (high & 0x1F));
}

void Voodoo::WriteBlitRegister(int reg, u32 value)
{
    if (reg == k_voodoo_blt_data)
    {
        WriteBlitData(value);
        return;
    }

    m_state.regs[reg] = value;

    bool launch = (reg == k_voodoo_blt_command) || (reg == k_voodoo_blt_dst_xy) || (reg == k_voodoo_blt_size);

    if (launch && ((value & k_voodoo2_blt_start) != 0))
        StartBlit();
}

void Voodoo::StartBlit()
{
    const u32* regs = m_state.regs;
    u32 destination = regs[k_voodoo_blt_dst_xy];
    u32 size = regs[k_voodoo_blt_size];
    m_extended.blit_active = false;

    switch (regs[k_voodoo_blt_command] & 0x07)
    {
        case 0:
            CopyRectangle();
            break;
        case 1:
            m_extended.blit_x = 0;
            m_extended.blit_y = 0;
            m_extended.blit_active = true;
            break;
        case 2:
            FillRectangle();
            break;
        case 3:
            FillPages((destination >> 16) & 0x3FF, ((size >> 16) & 0x3FF) + 1, destination & 0x1FF, (size & 0x1FF) + 1,
                (u16)regs[k_voodoo_blt_color]);
            break;
        default:
            break;
    }
}

void Voodoo::FillPages(u32 page, u32 count, u32 column, u32 columns, u16 color)
{
    u32 pages = (m_state.regs[k_voodoo_fbi_init2] >> 11) & 0x1FF;
    u32 buffers = GetAuxBase() == GetBufferBase(3) ? 4 : 3;
    u32 tiles = GetRowPixels() / 32;
    bool whole = (column == 0) && (columns == 512);
    count = MIN(count, VOODOO2_FB_PAGES - page);
    AddBusy(count * columns / 4);

    if (m_pipeline_dirty)
        UpdatePipeline();

    while (whole && (count > 0) && (pages > 0) && (tiles > 0) && (page < pages * buffers))
    {
        u32 buffer = page / pages;
        u32 first = (page % pages) * 2;
        u32 last = MIN(first + count * 2, pages * 2);
        s32 height = (s32)(pages * 2048 / (tiles * 32));
        page += (last - first) / 2;
        count -= (last - first) / 2;

        while (first < last)
        {
            u32 row = first / tiles;
            u32 start = first % tiles;
            bool full = (start == 0) && (last - first >= tiles);
            u32 rows = full ? (last - first) / tiles : 1;
            u32 end = full ? tiles : MIN(start + last - first, tiles);
            s32 bottom = MIN((s32)((row + rows) * 32), height);
            m_raster->FillRect(buffer * pages * 2048, (s32)(start * 32), (s32)(row * 32), (s32)(end * 32), bottom, color);
            first += full ? rows * tiles : end - start;
        }
    }

    if (count == 0)
        return;

    m_raster->Sync();

    for (u32 i = 0; i < count; i++)
    {
        u32 base = (page + i) * 2048;

        if (whole)
        {
            for (u32 j = 0; j < 2048; j++)
                m_frame_buffer[base + j] = color;
        }
        else
        {
            for (u32 j = column; j < MIN(column + columns, 512U); j++)
            {
                for (u32 k = 0; k < 4; k++)
                    m_frame_buffer[base + j * 4 + k] = color;
            }
        }

        m_dirty_pages[page + i] = 1;
    }

    m_raster->ReloadFrame();
}

u32 Voodoo::GetBlitAddress(u32 base, u32 stride, bool tiled, s32 x, s32 y) const
{
    if (tiled)
        return ((base & 0x3FF) * 2048 + (u32)y * (stride & 0x3F) * 32 + (u32)x) & (VOODOO2_FB_PIXELS - 1);

    return (((base & 0x3FFFF8) + (u32)y * (stride & 0xFF8)) / 2 + (u32)x) & (VOODOO2_FB_PIXELS - 1);
}

void Voodoo::WriteBlitPixel(s32 x, s32 y, u16 source)
{
    const u32* regs = m_state.regs;
    u32 command = regs[k_voodoo_blt_command];

    if ((command & k_voodoo2_blt_clip) != 0)
    {
        u32 clip_x = regs[k_voodoo_blt_clip_x];
        u32 clip_y = regs[k_voodoo_blt_clip_y];

        if ((x < (s32)((clip_x >> 16) & 0xFFF)) || (x >= (s32)(clip_x & 0xFFF)) || (y < (s32)((clip_y >> 16) & 0xFFF)) ||
            (y >= (s32)(clip_y & 0xFFF)))
            return;
    }

    u32 address = GetBlitAddress(regs[k_voodoo_blt_dst_base], regs[k_voodoo_blt_strides] >> 16,
        (command & k_voodoo2_blt_dest_tiled) != 0, x, y);
    u16 dest = m_frame_buffer[address];
    u32 select = 0;

    if (((command & k_voodoo2_blt_source_chroma) != 0) && is_in_range(source, regs[k_voodoo_blt_src_chroma]))
        select |= 0x02;

    if (((command & k_voodoo2_blt_dest_chroma) != 0) && is_in_range(dest, regs[k_voodoo_blt_dst_chroma]))
        select |= 0x01;

    u32 rop = (regs[k_voodoo_blt_rop] >> (select * 4)) & 0x0F;
    u32 result = 0;

    if ((rop & 0x01) != 0)
        result |= ~(u32)source & ~(u32)dest;

    if ((rop & 0x02) != 0)
        result |= ~(u32)source & dest;

    if ((rop & 0x04) != 0)
        result |= source & ~(u32)dest;

    if ((rop & 0x08) != 0)
        result |= source & dest;

    m_frame_buffer[address] = (u16)result;
    m_dirty_pages[address >> 11] = 1;
}

void Voodoo::FillRectangle()
{
    const u32* regs = m_state.regs;
    s32 width = sign_extend_12(regs[k_voodoo_blt_size]);
    s32 height = sign_extend_12(regs[k_voodoo_blt_size] >> 16);
    s32 x0 = (s32)(regs[k_voodoo_blt_dst_xy] & 0x7FF);
    s32 y0 = (s32)((regs[k_voodoo_blt_dst_xy] >> 16) & 0x7FF);
    s32 columns = abs(width) + 1;
    s32 rows = abs(height) + 1;
    u16 color = (u16)regs[k_voodoo_blt_color];

    m_raster->Sync();

    for (s32 y = 0; y < rows; y++)
    {
        for (s32 x = 0; x < columns; x++)
            WriteBlitPixel(width < 0 ? x0 - x : x0 + x, height < 0 ? y0 - y : y0 + y, color);
    }

    m_raster->ReloadFrame();
    AddBusy((u32)(columns * rows));
}

void Voodoo::CopyRectangle()
{
    const u32* regs = m_state.regs;
    s32 width = sign_extend_12(regs[k_voodoo_blt_size]);
    s32 height = sign_extend_12(regs[k_voodoo_blt_size] >> 16);
    s32 source_x = (s32)(regs[k_voodoo_blt_src_xy] & 0x7FF);
    s32 source_y = (s32)((regs[k_voodoo_blt_src_xy] >> 16) & 0x7FF);
    s32 dest_x = (s32)(regs[k_voodoo_blt_dst_xy] & 0x7FF);
    s32 dest_y = (s32)((regs[k_voodoo_blt_dst_xy] >> 16) & 0x7FF);
    s32 step_x = width < 0 ? -1 : 1;
    s32 step_y = height < 0 ? -1 : 1;
    s32 columns = abs(width) + 1;
    s32 rows = abs(height) + 1;
    bool tiled = (regs[k_voodoo_blt_command] & k_voodoo2_blt_source_tiled) != 0;

    m_raster->Sync();

    for (s32 y = 0; y < rows; y++)
    {
        for (s32 x = 0; x < columns; x++)
        {
            u32 address = GetBlitAddress(regs[k_voodoo_blt_src_base], regs[k_voodoo_blt_strides], tiled,
                source_x + x * step_x, source_y + y * step_y);
            WriteBlitPixel(dest_x + x * step_x, dest_y + y * step_y, m_frame_buffer[address]);
        }
    }

    m_raster->ReloadFrame();
    AddBusy((u32)(columns * rows) * 2);
}

void Voodoo::WriteBlitData(u32 value)
{
    if (!m_extended.blit_active)
        return;

    const u32* regs = m_state.regs;
    u32 command = regs[k_voodoo_blt_command];
    s32 width = (s32)(regs[k_voodoo_blt_size] & 0x7FF) + 1;
    s32 height = (s32)((regs[k_voodoo_blt_size] >> 16) & 0x7FF) + 1;
    s32 dest_x = (s32)(regs[k_voodoo_blt_dst_xy] & 0x7FF);
    s32 dest_y = (s32)((regs[k_voodoo_blt_dst_xy] >> 16) & 0x7FF);
    u32 format = (command >> 3) & 0x07;
    u32 lanes = (command >> 6) & 0x03;
    bool transparent = (command & k_voodoo2_blt_transparent) != 0;
    u32 colors = regs[k_voodoo_blt_color];

    if ((command & 0x100) != 0)
        value = swap_bytes(value);

    if ((command & 0x200) != 0)
        value = (value >> 16) | (value << 16);

    m_raster->Sync();

    int pixels = format < 2 ? 32 : format == 2 ? 2 : 1;
    s32 columns = format == 1 ? MIN(width, 8) : width;
    AddBusy((u32)pixels);

    for (int i = 0; i < pixels; i++)
    {
        u16 color = 0;
        bool visible = true;

        if (m_extended.blit_y >= height)
            break;

        if (format < 2)
        {
            bool set = ((value >> (i ^ 7)) & 0x01) != 0;
            color = (u16)(set ? colors : colors >> 16);
            visible = set || !transparent;
        }
        else if (format == 2)
        {
            color = (u16)(value >> (i * 16));

            if ((lanes & 0x01) != 0)
                color = (u16)((color & 0x07E0) | (color >> 11) | (color << 11));
        }
        else
        {
            u32 rgb = lanes < 2 ? value & 0x00FFFFFF : value >> 8;
            u32 mode = format == 3 ? 0 : format == 4 ? k_voodoo_fbz_dither | k_voodoo_fbz_dither_2x2 : k_voodoo_fbz_dither;

            if ((lanes & 0x01) != 0)
                rgb = ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16);

            color = m_raster->DitherPixel(mode, dest_x + m_extended.blit_x, dest_y + m_extended.blit_y, rgb);
        }

        s32 x = format == 1 ? i & 0x07 : m_extended.blit_x;

        if (visible && (x < columns))
            WriteBlitPixel(dest_x + x, dest_y + m_extended.blit_y, color);

        if (format == 1)
        {
            if (x == 7)
                m_extended.blit_y++;
        }
        else if (++m_extended.blit_x >= width)
        {
            m_extended.blit_x = 0;
            m_extended.blit_y++;

            if (format < 3)
                break;
        }
    }

    if (m_extended.blit_y >= height)
        m_extended.blit_active = false;

    m_raster->ReloadFrame();
}
