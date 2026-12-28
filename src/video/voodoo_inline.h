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

#ifndef VOODOO_INLINE_H
#define VOODOO_INLINE_H

#include "voodoo.h"

INLINE bool Voodoo::IsEnabled() const
{
    return m_enabled;
}

INLINE u64 Voodoo::GetEventClocks() const
{
    return m_enabled ? MIN(m_event_clocks, m_interrupt_clocks) : GDOX_NO_EVENT;
}

INLINE bool Voodoo::IsDisplayed() const
{
    return m_enabled && ((m_state.regs[k_voodoo_fbi_init0] & k_voodoo_init0_vga_pass) != 0) && m_video_timing.running;
}

INLINE bool Voodoo::IsPaired() const
{
    return m_paired;
}

INLINE bool Voodoo::IsPairLeader() const
{
    return m_paired && m_snooped;
}

INLINE bool Voodoo::IsSnooping() const
{
    return ((m_state.init_enable & k_voodoo2_enable_snoop) != 0) &&
        ((m_state.init_enable >> 24) == (m_peer->m_state.pci_base >> 24));
}

INLINE const Voodoo::Voodoo_Video& Voodoo::GetBeam() const
{
    return m_linked && !IsPairLeader() ? m_peer->m_video_timing : m_video_timing;
}

INLINE u32 Voodoo::GetLineParity() const
{
    return (m_state.init_enable & k_voodoo2_enable_odd_lines) != 0 ? 1 : 0;
}

INLINE const Voodoo::Voodoo_Video* Voodoo::GetVideo() const
{
    return &m_video_timing;
}

INLINE u16* Voodoo::GetFrameBuffer()
{
    return m_frame_buffer;
}

INLINE VoodooDac* Voodoo::GetDac()
{
    return m_dac;
}

INLINE VoodooTrex* Voodoo::GetTrex(int unit)
{
    return m_trex[unit];
}

INLINE int Voodoo::GetTrexCount() const
{
    return m_model == GDOX_VOODOO_2 ? VOODOO2_TREX_UNITS : 1;
}

INLINE int Voodoo::GetModel() const
{
    return m_model;
}

INLINE u32 Voodoo::GetFrameBufferSize() const
{
    return m_frame_buffer_pixels * 2;
}

INLINE bool Voodoo::IsCommandFifo() const
{
    return (m_model == GDOX_VOODOO_2) && ((m_state.regs[k_voodoo_fbi_init7] & k_voodoo2_init7_cmd_fifo) != 0);
}

INLINE bool Voodoo::IsTriple() const
{
    bool triple = (m_state.regs[k_voodoo_fbi_init2] & k_voodoo_init2_triple) != 0;

    if (m_model == GDOX_VOODOO_2)
    {
        u32 allocation = (m_state.regs[k_voodoo_fbi_init5] >> 9) & 0x03;
        return (allocation == 1) || (allocation == 2) || triple;
    }

    return triple;
}

INLINE u32 Voodoo::GetAuxBase() const
{
    if (!IsTriple())
        return GetBufferBase(2);

    if ((m_model == GDOX_VOODOO_2) && (((m_state.regs[k_voodoo_fbi_init5] >> 9) & 0x03) == 2))
        return GetBufferBase(3);

    return VOODOO_RASTER_NO_BUFFER;
}

INLINE int Voodoo::GetAuxBuffer() const
{
    return GetAuxBase() == GetBufferBase(3) ? 3 : 2;
}

INLINE bool Voodoo::IsStalled() const
{
    return m_state.swap_waiting || m_extended.interrupt_waiting;
}

INLINE u32 Voodoo::GetRowPixels() const
{
    if (m_model == GDOX_VOODOO_2)
    {
        u32 init1 = m_state.regs[k_voodoo_fbi_init1];
        u32 tiles = (((init1 >> 24) & 0x01) << 5) | (((init1 >> 4) & 0x0F) << 1) |
            ((m_state.regs[k_voodoo_fbi_init6] >> 30) & 0x01);
        return tiles * 32;
    }

    return ((m_state.regs[k_voodoo_fbi_init1] >> 4) & 0x0F) * 64;
}

INLINE u32 Voodoo::GetQueueCount() const
{
    return m_state.queue_count;
}

INLINE u64 Voodoo::GetBusyClocks() const
{
    return m_state.busy_clocks;
}

INLINE const u8* Voodoo::GetDirtyPages() const
{
    m_raster->Sync();
    return m_dirty_pages;
}

INLINE Voodoo::Voodoo_State* Voodoo::GetState()
{
    return &m_state;
}

INLINE Voodoo::Voodoo_Extended* Voodoo::GetExtended()
{
    return &m_extended;
}

#endif /* VOODOO_INLINE_H */
