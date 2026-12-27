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

#ifndef EMU8000_H
#define EMU8000_H

#include <iostream>
#include "../common/common.h"

#define EMU8000_VOICES 32
#define EMU8000_ROM_SIZE 0x100000
#define EMU8000_ROM_WORDS (EMU8000_ROM_SIZE / 2)
#define EMU8000_DRAM_SIZE 0x80000
#define EMU8000_DRAM_WORDS (EMU8000_DRAM_SIZE / 2)
#define EMU8000_PAGE_SHIFT 12
#define EMU8000_PAGES (EMU8000_DRAM_SIZE >> EMU8000_PAGE_SHIFT)
#define EMU8000_INIT_ARRAYS 4

class StateSerializer;

class EMU8000
{
public:
    enum EMU8000_Stream_Type
    {
        EMU8000_STREAM_LEFT_READ = 0,
        EMU8000_STREAM_RIGHT_READ,
        EMU8000_STREAM_LEFT_WRITE,
        EMU8000_STREAM_RIGHT_WRITE,
        EMU8000_STREAM_COUNT
    };

    struct EMU8000_Stream
    {
        u32 address;
        u16 data;
        u64 ready;
    };

    enum EMU8000_Envelope_Register
    {
        EMU8000_ENVVOL = 0,
        EMU8000_ATKHLDV,
        EMU8000_DCYSUSV,
        EMU8000_LFO1VAL,
        EMU8000_ENVVAL,
        EMU8000_ATKHLD,
        EMU8000_DCYSUS,
        EMU8000_LFO2VAL,
        EMU8000_ENVELOPE_REGISTER_COUNT
    };

    enum EMU8000_Modulation_Register
    {
        EMU8000_IP = 0,
        EMU8000_IFATN,
        EMU8000_PEFE,
        EMU8000_FMMOD,
        EMU8000_TREMFRQ,
        EMU8000_FM2FRQ2,
        EMU8000_MODULATION_REGISTER_COUNT = 8
    };

    enum EMU8000_Stage
    {
        EMU8000_STAGE_DELAY = 0,
        EMU8000_STAGE_ATTACK,
        EMU8000_STAGE_HOLD,
        EMU8000_STAGE_DECAY,
        EMU8000_STAGE_RELEASE,
        EMU8000_STAGE_COUNT
    };

    struct EMU8000_Envelope
    {
        u8 stage;
        u16 hold;
        u32 level;
    };

    struct EMU8000_Voice
    {
        u16 pitch;
        u16 fraction;
        u16 pitch_target;
        u8 reverb;
        u8 aux;
        u16 volume;
        u16 cutoff;
        u16 volume_target;
        u16 cutoff_target;
        u32 reserved[2];
        u32 loop_start;
        u32 loop_end;
        u32 address;
        u8 pan;
        u8 chorus;
        u8 control;
        u16 envelope[EMU8000_ENVELOPE_REGISTER_COUNT];
        u16 modulation[EMU8000_MODULATION_REGISTER_COUNT];
        EMU8000_Envelope volume_envelope;
        EMU8000_Envelope modulation_envelope;
        s32 filter[2];
    };

    struct EMU8000_State
    {
        EMU8000_Voice voices[EMU8000_VOICES];
        EMU8000_Stream streams[EMU8000_STREAM_COUNT];
        u16 init[EMU8000_INIT_ARRAYS][EMU8000_VOICES];
        u32 config[EMU8000_VOICES];
        u8 pointer;
        u64 sample_counter;
    };

public:
    EMU8000();
    ~EMU8000();
    bool LoadROM(const u8* data, u32 size);
    u32 GetROMCRC() const;
    void SetEnabled(bool enabled);
    void Reset();
    void Sample(s16& left, s16& right);
    u16 Read(u16 port, u8 phase, u32& wait_slots);
    u16 Peek(u16 port, u8 phase) const;
    void Write(u16 port, u16 value, u8 phase, u32& wait_slots);
    u16* GetDRAM();
    void SetDirtyTracking(bool enabled);
    const u8* GetDirtyPages() const;
    void ClearDirtyPages();
    EMU8000_State* GetState();
    void SaveState(std::ostream& stream);
    void LoadState(std::istream& stream);

private:
    u32 GetSoundRegister(const EMU8000_Voice& voice, int index) const;
    void SetSoundRegister(EMU8000_Voice& voice, int index, u32 value);
    u32 GetGlobalRegister(int channel, u64 slot) const;
    void WriteGlobalRegister(int channel, bool high, u16 value);
    void WriteEnvelope(EMU8000_Voice& voice, int index, u16 value);
    u64 GetSlot(u8 phase) const;
    u32 FinishTransfer(int type, u64 slot);
    void CompleteTransfers(u64 slot);
    void RescheduleTransfers(u64 slot);
    u64 FindTransferSlot(int type, u64 slot) const;
    void AllocateMemory();
    u16 ReadMemory(u32 address) const;
    void WriteMemory(u32 address, u16 value);
    void Serialize(StateSerializer& serializer);
    void SanitizeState();

private:
    EMU8000_State m_state;
    bool m_enabled;
    u32 m_rom_crc;
    u16* m_rom;
    u16* m_dram;
    bool m_dirty_tracking;
    u8 m_dirty_pages[EMU8000_PAGES];
};

static const u32 k_emu8000_dram_start = 0x200000;
static const u32 k_emu8000_reserved_start = 0xFFFFE0;

#include "emu8000_inline.h"

#endif /* EMU8000_H */
