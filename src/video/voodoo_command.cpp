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

#include <math.h>
#include "voodoo.h"
#include "voodoo_trex.h"
#include "video.h"
#include "../system/memory.h"
#include "../system/pic.h"
#include "../system/scheduler.h"
#include "../common/state_serializer.h"
#include "../common/trace_logger.h"

static const u8 k_voodoo_packed_color = 0x80;

static INLINE u32 swap_bytes(u32 value)
{
    return ((value >> 24) & 0xFF) | ((value >> 8) & 0xFF00) | ((value << 8) & 0xFF0000) | (value << 24);
}

static INLINE float word_to_float(u32 value)
{
    float result;
    memcpy(&result, &value, sizeof(result));
    return result;
}

static INLINE s64 double_to_s64(double value)
{
    return (s64)CLAMP(value, -9.0e18, 9.0e18);
}

bool Voodoo::IsImmediateRegister(int reg) const
{
    if (reg == k_voodoo_clut_data)
        return false;

    return (reg == k_voodoo_intr_ctrl) || ((reg >= k_voodoo_cmd_fifo_base) && (reg <= k_voodoo_cmd_fifo_holes)) ||
        ((reg >= k_voodoo_fbi_init4) && (reg <= k_voodoo_fbi_init7));
}

void Voodoo::WriteExtendedInit(int reg, u32 value, u64 clocks)
{
    u32* regs = m_state.regs;

    switch (reg)
    {
        case k_voodoo_intr_ctrl:
            WriteInterruptControl(value, clocks);
            return;
        case k_voodoo_cmd_fifo_base:
            m_raster->Sync();
            regs[reg] = value & 0x03FF03FF;
            break;
        case k_voodoo_cmd_fifo_bump:
            regs[k_voodoo_cmd_fifo_depth] = (regs[k_voodoo_cmd_fifo_depth] + (value & 0xFFFF)) & 0xFFFF;
            break;
        case k_voodoo_cmd_fifo_read:
        case k_voodoo_cmd_fifo_min:
        case k_voodoo_cmd_fifo_max:
            if (reg == k_voodoo_cmd_fifo_read)
                m_raster->Sync();

            regs[reg] = value & ~0x03U;
            break;
        case k_voodoo_cmd_fifo_depth:
        case k_voodoo_cmd_fifo_holes:
            regs[reg] = value & 0xFFFF;
            break;
        case k_voodoo_h_border:
        case k_voodoo_v_border:
            regs[reg] = value & 0x01FF01FF;
            return;
        case k_voodoo_border_color:
            regs[reg] = value & 0x00FFFFFF;
            return;
        case k_voodoo_v_retrace:
        case k_voodoo_hv_retrace:
            return;
        case k_voodoo_fbi_init5:
        case k_voodoo_fbi_init6:
        case k_voodoo_fbi_init7:
            if ((m_state.init_enable & k_voodoo_enable_init_writes) == 0)
                return;

            if (reg == k_voodoo_fbi_init5)
                value = (value & ~k_voodoo2_init5_straps) | (value & 0x19) | k_voodoo2_init5_strap_values;
            else if (reg == k_voodoo_fbi_init7)
            {
                value = (value & ~k_voodoo2_init7_straps) | k_voodoo2_init7_strap_values;

                if (((value ^ regs[reg]) & k_voodoo2_init7_cmd_fifo) != 0)
                    m_raster->Sync();
            }

            if ((reg != k_voodoo_fbi_init7) && (value != regs[reg]))
                m_raster->Sync();

            regs[reg] = value;
            m_pipeline_dirty = true;
            UpdateVideo(clocks);
            break;
        default:
            WriteInit(reg, value, clocks);
            return;
    }

    m_fifo_check = 0;
    RunQueue(clocks);
}

u32 Voodoo::GetHVRetrace(u64 clocks) const
{
    const Voodoo_Video& beam = GetBeam();

    if (!beam.running || (clocks < m_state.frame_start_clocks) || (beam.line_fixed == 0))
        return 0;

    u64 frame = MAX((beam.frame_fixed + m_state.frame_fraction) >> 32, (u64)1);
    u64 elapsed = ((clocks - m_state.frame_start_clocks) % frame) << 32;
    elapsed = elapsed >= m_state.frame_fraction ? elapsed - m_state.frame_fraction : 0;
    u64 position = ((elapsed % beam.line_fixed) >> 16) * beam.h_total;
    u32 column = (u32)(position / MAX(beam.line_fixed >> 16, (u64)1));
    return ((column & 0x7FF) << 16) | GetVRetrace(clocks);
}

u32 Voodoo::ReadSiliconProcess() const
{
    u32 value = m_extended.silicon_process;
    u32 load = (value >> 16) & 0xFFF;
    u64 elapsed = (m_scheduler->GetClocks() - m_extended.silicon_clocks) * 33000000 / GDOX_MACHINE_CLOCK_RATE;
    u32 count = (u32)MIN(elapsed, (u64)load);
    u32 oscillator = (value & 0x10000000) != 0 ? count : 0;
    return (value & 0xF0000000) | ((load - count) << 16) | oscillator;
}

void Voodoo::AddSwapHistory()
{
    m_extended.swap_history = (m_extended.swap_history << 4) | MIN((u32)m_state.retrace_count, 0x0FU);
}

void Voodoo::WriteUserInterrupt(u32 value)
{
    if ((m_state.regs[k_voodoo_intr_ctrl] & k_voodoo2_intr_user) == 0)
        return;

    if ((value & 0x01) != 0)
    {
        m_state.regs[k_voodoo_intr_ctrl] = (m_state.regs[k_voodoo_intr_ctrl] & ~k_voodoo2_intr_tag) |
            (((value >> 2) & 0xFF) << 12);
        RaiseInterrupt(k_voodoo2_intr_user);
    }

    if (((value & 0x02) != 0) &&
        ((m_state.regs[k_voodoo_intr_ctrl] & (k_voodoo2_intr_user << k_voodoo2_intr_flag_shift)) != 0))
        m_extended.interrupt_waiting = true;
}

void Voodoo::WriteInterruptControl(u32 value, u64 clocks)
{
    u32 flags = m_state.regs[k_voodoo_intr_ctrl] & value & k_voodoo2_intr_flags;
    m_state.regs[k_voodoo_intr_ctrl] = (m_state.regs[k_voodoo_intr_ctrl] & k_voodoo2_intr_tag) | flags |
        (value & k_voodoo2_intr_enables);

    if (((value & k_voodoo2_intr_inactive) != 0) && (flags == 0))
        m_extended.interrupt_active = false;

    if (m_extended.interrupt_waiting && ((flags & (k_voodoo2_intr_user << k_voodoo2_intr_flag_shift)) == 0))
    {
        m_extended.interrupt_waiting = false;
        ResumeQueue(clocks);
    }

    UpdateInterrupt();
    ScheduleInterrupts(clocks);

    if (IsValidPointer(m_video))
        m_video->ScheduleEvent();
}

void Voodoo::RaiseInterrupt(u32 flag)
{
    if ((m_state.regs[k_voodoo_intr_ctrl] & flag) == 0)
        return;

    m_state.regs[k_voodoo_intr_ctrl] |= flag << k_voodoo2_intr_flag_shift;
    m_extended.interrupt_active = true;
    UpdateInterrupt();
}

void Voodoo::UpdateInterrupt()
{
    if (!IsValidPointer(m_pic))
        return;

    bool active = m_enabled && (m_model == GDOX_VOODOO_2) && m_extended.interrupt_active &&
        ((m_state.init_enable & k_voodoo2_enable_interrupts) != 0);
    int line = active && (m_state.pci_line < 16) ? m_state.pci_line : -1;
    PIC::PIC_Source source = m_board == 0 ? PIC::PIC_SOURCE_VOODOO : PIC::PIC_SOURCE_VOODOO_SECOND;

    if (line == m_interrupt_line)
        return;

    if (m_interrupt_line >= 0)
        m_pic->SetIRQLine(m_interrupt_line, false, source);

    if (line >= 0)
        m_pic->SetIRQLine(line, true, source);

    m_interrupt_line = line;
}

void Voodoo::ScheduleInterrupts(u64 clocks)
{
    const Voodoo_Video& beam = GetBeam();
    u32 enables = m_state.regs[k_voodoo_intr_ctrl];
    u64 pending = m_interrupt_clocks;
    m_interrupt_clocks = GDOX_NO_EVENT;

    if ((m_model != GDOX_VOODOO_2) || !m_enabled || !beam.running || (clocks < m_state.frame_start_clocks) ||
        ((enables & (k_voodoo2_intr_hsync_start | k_voodoo2_intr_hsync_end | k_voodoo2_intr_vsync_end)) == 0))
        return;

    u64 line_fixed = beam.line_fixed;
    u64 start = m_state.frame_start_clocks;
    u64 fraction = m_state.frame_fraction;
    u64 sync_end = line_fixed / beam.h_total * ((m_state.regs[k_voodoo_h_sync] & 0x1FF) + 1);
    u64 line = ((clocks - start) << 32) / line_fixed;
    u64 next = GDOX_NO_EVENT;

    for (u64 i = line; i <= line + 1; i++)
    {
        u64 rise = start + ((i * line_fixed + fraction) >> 32);
        u64 fall = start + ((i * line_fixed + sync_end + fraction) >> 32);

        if ((enables & k_voodoo2_intr_hsync_start) != 0)
        {
            if ((rise == clocks) && (pending == clocks))
                RaiseInterrupt(k_voodoo2_intr_hsync_start);
            else if (rise > clocks)
                next = MIN(next, rise);
        }

        if ((enables & k_voodoo2_intr_hsync_end) != 0)
        {
            if ((fall == clocks) && (pending == clocks))
                RaiseInterrupt(k_voodoo2_intr_hsync_end);
            else if (fall > clocks)
                next = MIN(next, fall);
        }
    }

    if ((enables & k_voodoo2_intr_vsync_end) != 0)
    {
        u64 end = start + ((beam.v_sync * line_fixed + fraction) >> 32);

        if ((end == clocks) && (pending == clocks))
            RaiseInterrupt(k_voodoo2_intr_vsync_end);
        else if (end > clocks)
            next = MIN(next, end);
    }

    m_interrupt_clocks = next;
}

void Voodoo::ResetFifo()
{
    memset(&m_extended.packet, 0, sizeof(m_extended.packet));
    m_extended.packet.type = k_voodoo_packet_none;
    m_extended.fifo_words = 0;
    m_extended.fifo_starved = true;
    m_fifo_check = 0;
}

void Voodoo::WriteCommandFifo(u32 offset, u32 value)
{
    if ((m_state.init_enable & k_voodoo_enable_fifo_writes) == 0)
        return;

    if ((offset & 0x40000) != 0)
        value = swap_bytes(value);

    if ((m_state.regs[k_voodoo_fbi_init7] & k_voodoo2_init7_off_screen) == 0)
    {
        u64 clocks = GetAccessClocks();
        Synchronize(clocks);
        Push(k_voodoo2_queue_command, value, clocks);
        return;
    }

    u32 base = (m_state.regs[k_voodoo_cmd_fifo_base] & 0x3FF) << 12;
    u32 address = (base + (offset & 0x3FFFC)) & (VOODOO2_FB_SIZE - 1);
    m_raster->WriteWord(address, value);
    m_dirty_pages[address >> 12] = 1;
    PublishFifo(address);

    if (m_state.regs[k_voodoo_cmd_fifo_depth] >= m_fifo_check)
        ServiceFifo();
}

void Voodoo::PublishFifo(u32 address)
{
    u32* regs = m_state.regs;

    if ((regs[k_voodoo_fbi_init7] & k_voodoo2_init7_no_holes) != 0)
        return;

    s32 current = (s32)address;
    s32 lowest = (s32)regs[k_voodoo_cmd_fifo_min];
    s32 highest = (s32)regs[k_voodoo_cmd_fifo_max];
    u32 holes = regs[k_voodoo_cmd_fifo_holes];

    if ((current <= lowest) && (holes == 0))
    {
        lowest = (s32)((regs[k_voodoo_cmd_fifo_base] & 0x3FF) << 12) - 4;
        highest = lowest;
    }

    if (current > highest)
    {
        holes += (u32)(current - highest) / 4 - 1;
        highest = current;
    }
    else if ((current > lowest) && (current < highest) && (holes > 0))
        holes--;

    if (holes == 0)
    {
        regs[k_voodoo_cmd_fifo_depth] = (regs[k_voodoo_cmd_fifo_depth] + (u32)(highest - lowest) / 4) & 0xFFFF;
        lowest = highest;
    }

    regs[k_voodoo_cmd_fifo_min] = (u32)lowest;
    regs[k_voodoo_cmd_fifo_max] = (u32)highest;
    regs[k_voodoo_cmd_fifo_holes] = holes & 0xFFFF;
}

void Voodoo::ServiceFifo()
{
    Synchronize(GetAccessClocks());
}

void Voodoo::RunFifo(u64 clocks)
{
    u32* regs = m_state.regs;

    while ((regs[k_voodoo_cmd_fifo_depth] > 0) && !IsStalled())
    {
        if (m_extended.fifo_starved)
        {
            m_extended.fifo_starved = false;
            ResumeQueue(clocks);
        }

        if (m_state.busy_clocks > clocks)
            break;

        u32 pixel = (regs[k_voodoo_cmd_fifo_read] & (VOODOO2_FB_SIZE - 4)) >> 1;
        u32 word = m_frame_buffer[pixel] | ((u32)m_frame_buffer[pixel + 1] << 16);
        regs[k_voodoo_cmd_fifo_read] += 4;
        regs[k_voodoo_cmd_fifo_depth]--;
        m_extended.fifo_words++;
        RunCommand(word);

        if ((m_extended.fifo_words >= 16) && (m_extended.packet.type != 3))
        {
            AddBusy(m_extended.fifo_words);
            m_extended.fifo_words = 0;
        }
    }

    if ((regs[k_voodoo_cmd_fifo_depth] == 0) && !m_extended.fifo_starved)
    {
        if (m_extended.packet.type == k_voodoo_packet_none)
        {
            AddBusy(m_extended.fifo_words);
            m_extended.fifo_words = 0;
        }

        m_extended.fifo_starved = true;
    }

    UpdateFifoCheck(clocks);
}

void Voodoo::UpdateFifoCheck(u64 clocks)
{
    u32 depth = m_state.regs[k_voodoo_cmd_fifo_depth];

    if (IsStalled() || (m_state.busy_clocks > clocks))
        m_fifo_check = depth + k_voodoo2_fifo_batch;
    else
        m_fifo_check = depth + MIN(GetPacketWords(), k_voodoo2_fifo_batch);
}

u32 Voodoo::GetPacketWords() const
{
    const Voodoo_Packet& packet = m_extended.packet;

    if (packet.type == k_voodoo_packet_none)
        return 1;

    if (packet.type == 3)
        return packet.vertices * m_packet_value_count - packet.step + packet.padding;

    return MAX(packet.remaining + packet.padding, 1U);
}

void Voodoo::RunCommand(u32 word)
{
    Voodoo_Packet& packet = m_extended.packet;

    switch (packet.type)
    {
        case k_voodoo_packet_none:
            RunHeader(word);
            return;
        case 1:
        {
            packet.remaining--;
            int reg = (int)(packet.address & 0xFF);

            if (!IsImmediateRegister(reg))
                WriteChipRegister((packet.address >> 8) & 0x0F, reg, word);

            packet.address += packet.step;
            break;
        }
        case 2:
        case 4:
        {
            if (packet.remaining == 0)
                break;

            while ((packet.mask & 0x01) == 0)
            {
                packet.mask >>= 1;
                packet.address++;
            }

            int reg = (int)(packet.address & 0xFF);
            packet.mask >>= 1;
            packet.remaining--;

            if (!IsImmediateRegister(reg))
                WriteChipRegister((packet.address >> 8) & 0x0F, reg, word);

            packet.address++;
            break;
        }
        case 3:
            RunVertexWord(word);
            return;
        case 5:
        {
            if (packet.step == 0)
            {
                packet.address = word & 0x01FFFFFC;
                packet.step = 1;
                packet.remaining--;
                break;
            }

            packet.remaining--;
            u32 disabled = packet.step == 1 ? packet.first_mask : packet.remaining == 0 ? packet.last_mask : 0;
            packet.step = 2;

            if (packet.command == 2)
            {
                u32 lanes = ((disabled & 0x03) != 0x03 ? 0x01 : 0) | ((disabled & 0x0C) != 0x0C ? 0x02 : 0);

                if (lanes != 0)
                    WriteLFB(packet.address & 0x3FFFFC, word, lanes);
            }
            else if ((packet.command == 3) && (disabled != 0x0F))
                WriteTexture(packet.address & 0x7FFFFC, word, disabled);

            packet.address += 4;
            break;
        }
        default:
            packet.remaining--;
            break;
    }

    if ((packet.type != k_voodoo_packet_none) && (packet.remaining == 0))
    {
        if (packet.padding > 0)
        {
            packet.type = 6;
            packet.remaining = packet.padding;
            packet.padding = 0;
        }
        else
            packet.type = k_voodoo_packet_none;
    }
}

void Voodoo::RunHeader(u32 word)
{
    Voodoo_Packet& packet = m_extended.packet;
    u32 type = word & 0x07;
    packet.command = (word >> 3) & 0x07;
    packet.padding = 0;
    packet.step = 0;
    packet.remaining = 0;

    switch (type)
    {
        case 0:
        {
            u32 target = ((word >> 6) & 0x7FFFFF) << 2;

            if (packet.command == 1)
            {
                m_extended.fifo_return = m_state.regs[k_voodoo_cmd_fifo_read];
                m_state.regs[k_voodoo_cmd_fifo_read] = target;
            }
            else if (packet.command == 2)
                m_state.regs[k_voodoo_cmd_fifo_read] = m_extended.fifo_return;
            else if (packet.command == 3)
                m_state.regs[k_voodoo_cmd_fifo_read] = target;
            else if (packet.command == 4)
            {
                packet.type = 6;
                packet.remaining = 1;
            }
            return;
        }
        case 1:
            packet.address = (word >> 3) & 0xFFF;
            packet.step = (word >> 15) & 0x01;
            packet.remaining = word >> 16;
            break;
        case 2:
            packet.address = 0x100 | (u32)k_voodoo_blt_src_base;
            packet.mask = word >> 3;
            break;
        case 3:
        {
            u32 mask = (word >> 10) & 0xFF;
            bool packed = (word & 0x10000000) != 0;
            m_state.regs[k_voodoo_setup_mode] = mask | (((word >> 22) & 0x0F) << 16);
            packet.mask = mask | (packed ? 0x100 : 0);
            packet.vertices = (word >> 6) & 0x0F;
            packet.padding = word >> 29;
            packet.first_mask = 0;

            if (packet.vertices == 0)
                return;

            BuildPacketValues();
            packet.type = 3;
            return;
        }
        case 4:
            packet.address = (word >> 3) & 0xFFF;
            packet.mask = (word >> 15) & 0x3FFF;
            packet.padding = word >> 29;
            break;
        case 5:
            packet.command = word >> 30;
            packet.first_mask = (word >> 26) & 0x0F;
            packet.last_mask = (word >> 22) & 0x0F;
            packet.remaining = ((word >> 3) & 0x7FFFF) + 1;
            break;
        default:
            return;
    }

    if ((type == 2) || (type == 4))
    {
        for (u32 mask = packet.mask; mask != 0; mask &= mask - 1)
            packet.remaining++;
    }

    if (packet.remaining > 0)
        packet.type = type;
    else if (packet.padding > 0)
    {
        packet.type = 6;
        packet.remaining = packet.padding;
        packet.padding = 0;
    }
}

void Voodoo::BuildPacketValues()
{
    u32 mask = m_extended.packet.mask;
    u32 count = 0;
    m_packet_values[count++] = (u8)k_voodoo2_vertex_x;
    m_packet_values[count++] = (u8)k_voodoo2_vertex_y;

    if ((mask & 0x100) != 0)
    {
        if ((mask & (k_voodoo2_setup_rgb | k_voodoo2_setup_alpha)) != 0)
            m_packet_values[count++] = k_voodoo_packed_color;
    }
    else
    {
        if ((mask & k_voodoo2_setup_rgb) != 0)
        {
            for (int i = 0; i < 3; i++)
                m_packet_values[count++] = (u8)(k_voodoo2_vertex_red + i);
        }

        if ((mask & k_voodoo2_setup_alpha) != 0)
            m_packet_values[count++] = (u8)k_voodoo2_vertex_alpha;
    }

    if ((mask & k_voodoo2_setup_z) != 0)
        m_packet_values[count++] = (u8)k_voodoo2_vertex_z;

    if ((mask & k_voodoo2_setup_wb) != 0)
        m_packet_values[count++] = (u8)k_voodoo2_vertex_wb;

    if ((mask & k_voodoo2_setup_w0) != 0)
        m_packet_values[count++] = (u8)k_voodoo2_vertex_w0;

    if ((mask & k_voodoo2_setup_st0) != 0)
    {
        m_packet_values[count++] = (u8)k_voodoo2_vertex_s0;
        m_packet_values[count++] = (u8)(k_voodoo2_vertex_s0 + 1);
    }

    if ((mask & k_voodoo2_setup_w1) != 0)
        m_packet_values[count++] = (u8)k_voodoo2_vertex_w1;

    if ((mask & k_voodoo2_setup_st1) != 0)
    {
        m_packet_values[count++] = (u8)k_voodoo2_vertex_s1;
        m_packet_values[count++] = (u8)(k_voodoo2_vertex_s1 + 1);
    }

    m_packet_value_count = count;
}

void Voodoo::RunVertexWord(u32 word)
{
    Voodoo_Packet& packet = m_extended.packet;
    u8 value = m_packet_values[packet.step++];

    if (value == k_voodoo_packed_color)
        SetVertexColor(word, (packet.mask & k_voodoo2_setup_rgb) != 0, (packet.mask & k_voodoo2_setup_alpha) != 0);
    else
        m_extended.vertex[value] = word_to_float(word);

    if (packet.step < m_packet_value_count)
        return;

    packet.step = 0;
    packet.vertices--;
    SetupVertex(packet.command == 0 ? packet.first_mask == 0 : (packet.command == 1) && (packet.first_mask == 0));
    packet.first_mask = packet.command == 0 ? (packet.first_mask + 1) % 3 : 1;

    if (packet.vertices > 0)
        return;

    packet.type = packet.padding > 0 ? 6 : k_voodoo_packet_none;
    packet.remaining = packet.padding;
    packet.padding = 0;
}

void Voodoo::SetVertexColor(u32 color, bool rgb, bool alpha)
{
    if (rgb)
    {
        m_extended.vertex[k_voodoo2_vertex_red] = (float)((color >> 16) & 0xFF);
        m_extended.vertex[k_voodoo2_vertex_red + 1] = (float)((color >> 8) & 0xFF);
        m_extended.vertex[k_voodoo2_vertex_red + 2] = (float)(color & 0xFF);
    }

    if (alpha)
        m_extended.vertex[k_voodoo2_vertex_alpha] = (float)(color >> 24);
}

void Voodoo::WriteSetupRegister(int reg, u32 value)
{
    switch (reg)
    {
        case k_voodoo_setup_mode:
            m_state.regs[reg] = value & 0x000F00FF;
            break;
        case k_voodoo_setup_vx:
        case k_voodoo_setup_vy:
            m_extended.vertex[reg - k_voodoo_setup_vx] = word_to_float(value);
            break;
        case k_voodoo_setup_argb:
            SetVertexColor(value, true, true);
            break;
        case k_voodoo_setup_draw:
            SetupVertex(false);
            break;
        case k_voodoo_setup_begin:
            SetupVertex(true);
            break;
        default:
            m_extended.vertex[k_voodoo2_vertex_red + reg - k_voodoo_setup_red] = word_to_float(value);
            break;
    }
}

void Voodoo::SetupVertex(bool begin)
{
    Voodoo_Extended& e = m_extended;

    if (begin)
    {
        memcpy(e.vertices[0], e.vertex, sizeof(e.vertex));
        e.setup_count = 1;
        e.setup_parity = false;
        return;
    }

    if (e.setup_count < 2)
    {
        memcpy(e.vertices[1], e.vertex, sizeof(e.vertex));
        e.setup_count = 2;
        return;
    }

    SetupTriangle(e.vertices[0], e.vertices[1], e.vertex);

    if ((m_state.regs[k_voodoo_setup_mode] & k_voodoo2_setup_fan) == 0)
        memcpy(e.vertices[0], e.vertices[1], sizeof(e.vertex));

    memcpy(e.vertices[1], e.vertex, sizeof(e.vertex));
    e.setup_parity = !e.setup_parity;
}

void Voodoo::SetupTriangle(const float* a, const float* b, const float* c)
{
    u32 mode = m_state.regs[k_voodoo_setup_mode];
    Voodoo_Params& params = m_state.params;
    const float* vertices[3] = { a, b, c };
    s32* v = params.vertex;

    for (int i = 0; i < 3; i++)
    {
        for (int j = 0; j < 2; j++)
            v[i * 2 + j] = (s32)(s16)(s64)floor(CLAMP((double)vertices[i][j], -1.0e9, 1.0e9) * 16.0 + 0.5);
    }

    s32 abx = v[0] - v[2];
    s32 aby = v[1] - v[3];
    s32 bcx = v[2] - v[4];
    s32 bcy = v[3] - v[5];
    s64 area = (s64)abx * bcy - (s64)bcx * aby;
    bool strip = (mode & k_voodoo2_setup_fan) == 0;
    bool negative = (mode & k_voodoo2_setup_cull_negative) != 0;
    bool subpixel = (m_state.regs[k_voodoo_fbz_color_path] & k_voodoo_fbz_cp_param_adjust) != 0;

    if (strip && ((mode & k_voodoo2_setup_no_alternate) == 0) && m_extended.setup_parity)
        negative = !negative;

    if ((area == 0) || (((mode & k_voodoo2_setup_cull) != 0) && ((area < 0) == negative)))
    {
        if (unlikely(m_trace_logger->IsEventEnabled(TRACE_VOODOO, TRACE_VOODOO_CULLED)))
            TraceEvent(TRACE_VOODOO_CULLED, TRACE_VOODOO_TRIANGLE, area < 0 ? 0x80000000 : 0, area != 0 ? 1 : 0, 0, 0);

        AddBusy(MAX(subpixel ? 16U : 7U, m_extended.fifo_words));
        m_extended.fifo_words = 0;
        return;
    }

    double inverse = 16.0 / (double)area;
    double xab = abx * inverse;
    double yab = aby * inverse;
    double xbc = bcx * inverse;
    double ybc = bcy * inverse;

    for (int i = 0; i < 5; i++)
    {
        u32 bit = i < 3 ? k_voodoo2_setup_rgb : i == 3 ? k_voodoo2_setup_alpha : k_voodoo2_setup_z;

        if ((mode & bit) == 0)
            continue;

        int index = k_voodoo2_vertex_red + i;
        double pab = ((double)a[index] - b[index]) * 4096.0;
        double pbc = ((double)b[index] - c[index]) * 4096.0;
        params.start[i] = (u32)double_to_s64(a[index] * 4096.0);
        params.dx[i] = (u32)double_to_s64(pab * ybc - pbc * yab);
        params.dy[i] = (u32)double_to_s64(pbc * xab - pab * xbc);
    }

    s64 values[VOODOO2_VERTEX_VALUES][3];
    u32 ready = 0;
    int wb = (mode & k_voodoo2_setup_wb) != 0 ? k_voodoo2_vertex_wb : -1;
    int w0 = (mode & k_voodoo2_setup_w0) != 0 ? k_voodoo2_vertex_w0 : wb;
    int w1 = (mode & k_voodoo2_setup_w1) != 0 ? k_voodoo2_vertex_w1 : w0;
    int st0 = (mode & k_voodoo2_setup_st0) != 0 ? k_voodoo2_vertex_s0 : -1;
    int st1 = (mode & k_voodoo2_setup_st1) != 0 ? k_voodoo2_vertex_s1 : st0;
    int wanted[7] = { wb, w0, w1, st0, st0 < 0 ? -1 : st0 + 1, st1, st1 < 0 ? -1 : st1 + 1 };

    for (int i = 0; i < 7; i++)
    {
        int index = wanted[i];

        if ((index < 0) || ((ready & (1U << index)) != 0))
            continue;

        double pab = ((double)a[index] - b[index]) * 4294967296.0;
        double pbc = ((double)b[index] - c[index]) * 4294967296.0;
        values[index][0] = double_to_s64(a[index] * 4294967296.0);
        values[index][1] = double_to_s64(pab * ybc - pbc * yab);
        values[index][2] = double_to_s64(pbc * xab - pab * xbc);
        ready |= 1U << index;
    }

    if (wb >= 0)
    {
        params.start_w = values[wb][0];
        params.dwdx = values[wb][1];
        params.dwdy = values[wb][2];
    }

    for (int unit = 0; unit < VOODOO2_TREX_UNITS; unit++)
    {
        VoodooTrex::VoodooTrex_State* trex = m_trex[unit]->GetState();
        int w = unit == 0 ? w0 : w1;
        int st = unit == 0 ? st0 : st1;

        if (w >= 0)
        {
            trex->start_w = values[w][0];
            trex->dwdx = values[w][1];
            trex->dwdy = values[w][2];
        }

        if (st >= 0)
        {
            trex->start_s = values[st][0];
            trex->dsdx = values[st][1];
            trex->dsdy = values[st][2];
            trex->start_t = values[st + 1][0];
            trex->dtdx = values[st + 1][1];
            trex->dtdy = values[st + 1][2];
        }
    }

    if (subpixel)
        CorrectSubpixel();

    DrawTriangle(area < 0 ? 0x80000000 : 0, subpixel);
}

void Voodoo::SerializeExtended(StateSerializer& serializer)
{
    Voodoo_Extended& e = m_extended;
    Voodoo_Packet& packet = e.packet;
    G_SERIALIZE(serializer, e.config_scratch);
    G_SERIALIZE(serializer, e.silicon_process);
    G_SERIALIZE(serializer, e.silicon_clocks);
    G_SERIALIZE(serializer, e.swap_history);
    G_SERIALIZE(serializer, e.triangles_out);
    G_SERIALIZE(serializer, e.flip_pending);
    G_SERIALIZE(serializer, e.interrupt_waiting);
    G_SERIALIZE(serializer, e.interrupt_active);
    G_SERIALIZE(serializer, e.fifo_return);
    G_SERIALIZE(serializer, m_fifo_check);
    G_SERIALIZE(serializer, e.fifo_words);
    G_SERIALIZE(serializer, e.fifo_starved);
    G_SERIALIZE(serializer, packet.type);
    G_SERIALIZE(serializer, packet.remaining);
    G_SERIALIZE(serializer, packet.address);
    G_SERIALIZE(serializer, packet.mask);
    G_SERIALIZE(serializer, packet.command);
    G_SERIALIZE(serializer, packet.padding);
    G_SERIALIZE(serializer, packet.vertices);
    G_SERIALIZE(serializer, packet.step);
    G_SERIALIZE(serializer, packet.first_mask);
    G_SERIALIZE(serializer, packet.last_mask);
    G_SERIALIZE_ARRAY(serializer, e.vertex, VOODOO2_VERTEX_VALUES);
    G_SERIALIZE_ARRAY(serializer, &e.vertices[0][0], 3 * VOODOO2_VERTEX_VALUES);
    G_SERIALIZE(serializer, e.setup_count);
    G_SERIALIZE(serializer, e.setup_parity);
    G_SERIALIZE(serializer, e.blit_x);
    G_SERIALIZE(serializer, e.blit_y);
    G_SERIALIZE(serializer, e.blit_active);
}

void Voodoo::SanitizeExtended()
{
    Voodoo_Extended& e = m_extended;
    Voodoo_Packet& packet = e.packet;
    e.setup_count = MIN(e.setup_count, 2U);
    e.blit_x = CLAMP(e.blit_x, 0, 0xFFF);
    e.blit_y = CLAMP(e.blit_y, 0, 0xFFF);
    m_state.init_enable = (m_state.init_enable & ~k_voodoo2_enable_read_only) | k_voodoo2_enable_revision;
    m_state.regs[k_voodoo_cmd_fifo_depth] &= 0xFFFF;
    BuildPacketValues();

    bool valid = packet.type == 3 ? (packet.vertices > 0) && (packet.vertices < 16) && (packet.step < m_packet_value_count) :
        (packet.type >= 1) && (packet.type <= 6) && (packet.remaining > 0);

    if (((packet.type == 2) || (packet.type == 4)) && (packet.mask == 0))
        valid = false;

    if (!valid && (packet.type != k_voodoo_packet_none))
        ResetFifo();

    m_fifo_check = MIN(m_fifo_check, m_state.regs[k_voodoo_cmd_fifo_depth] + k_voodoo2_fifo_batch);
    m_interrupt_clocks = GDOX_NO_EVENT;
    m_interrupt_line = -1;
    UpdateInterrupt();
}
