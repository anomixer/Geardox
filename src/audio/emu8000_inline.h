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

#ifndef EMU8000_INLINE_H
#define EMU8000_INLINE_H

#include "emu8000.h"

INLINE u32 EMU8000::GetROMCRC() const
{
    return m_rom_crc;
}

INLINE u16* EMU8000::GetROM()
{
    return m_rom;
}

INLINE u16* EMU8000::GetDRAM()
{
    return m_dram;
}

INLINE const u8* EMU8000::GetDirtyPages() const
{
    return m_dirty_pages;
}

INLINE EMU8000::EMU8000_State* EMU8000::GetState()
{
    return &m_state;
}

INLINE bool EMU8000::IsVoiceInUse(const EMU8000_Voice& voice)
{
    return ((voice.control & 0x04) != 0) || (voice.volume != 0) || (voice.volume_target != 0);
}

INLINE bool EMU8000::IsVoiceFM(const EMU8000_Voice& voice)
{
    return voice.address >= k_emu8000_reserved_start;
}

INLINE u64 EMU8000::GetSlot(u8 phase) const
{
    return (m_state.sample_counter * EMU8000_VOICES) + (phase >> 3);
}

INLINE u16 EMU8000::ReadMemory(u32 address) const
{
    if (address >= k_emu8000_dram_start)
        return address < k_emu8000_reserved_start ? m_dram[address & (EMU8000_DRAM_WORDS - 1)] : 0;

    return address < EMU8000_ROM_WORDS ? m_rom[address] : 0xFFFF;
}

INLINE s16& EMU8000::GetDelayWord(u32 address)
{
    return m_state.delay[(address + (u32)m_state.sample_counter) & (EMU8000_DELAY_WORDS - 1)];
}

INLINE u16 EMU8000::GetEffectAddress(int slot) const
{
    return m_state.init[slot / 16][(slot % 16) * 2];
}

INLINE u16 EMU8000::GetEffectWord(int slot) const
{
    return m_state.init[slot / 16][((slot % 16) * 2) + 1];
}

INLINE u8 EMU8000::GetEffectLevel(int slot) const
{
    return (u8)GetEffectWord(slot);
}

INLINE s32 EMU8000::GetDiffusion(int slot) const
{
    return (s8)(GetEffectLevel(slot) & 0xF0);
}

#endif /* EMU8000_INLINE_H */
