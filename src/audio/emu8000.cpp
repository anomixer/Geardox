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

#include "emu8000.h"
#include "../common/byte_order.h"
#include "../common/state_serializer.h"
#include "../media/crc.h"

static const u32 k_emu8000_address_mask = 0xFFFFFF;
static const u16 k_emu8000_id = 0x000C;
static const u16 k_emu8000_rom_id[2] = { 0x314D, 0x474D };
static const int k_emu8000_hwcf1 = 29;
static const int k_emu8000_hwcf2 = 30;
static const int k_emu8000_hwcf3 = 31;
static const int k_emu8000_stream_channel = 20;
static const int k_emu8000_data_channel = 26;
static const int k_emu8000_counter_channel = 27;
static const u8 k_emu8000_transfer = 0x04;

static u32 replace_half(u32 previous, bool high, u16 value)
{
    return high ? (previous & 0x0000FFFF) | ((u32)value << 16) : (previous & 0xFFFF0000) | value;
}

static bool is_valid_rom(const u16* words)
{
    u16 sum = 0;

    for (int i = 0; i < EMU8000_ROM_WORDS; i++)
        sum += words[i];

    return (words[2] == k_emu8000_rom_id[0]) && (words[3] == k_emu8000_rom_id[1]) && (sum == words[4]) &&
        ((u16)(words[4] + words[5]) == 0);
}

EMU8000::EMU8000()
{
    InitPointer(m_rom);
    InitPointer(m_dram);
    m_enabled = false;
    m_rom_crc = 0;
    m_dirty_tracking = false;
    memset(m_dirty_pages, 0, sizeof(m_dirty_pages));
    memset(&m_state, 0, sizeof(m_state));
}

EMU8000::~EMU8000()
{
    SafeDeleteArray(m_dram);
    SafeDeleteArray(m_rom);
}

void EMU8000::SetEnabled(bool enabled)
{
    m_enabled = enabled;

    if (enabled)
        AllocateMemory();
}

void EMU8000::AllocateMemory()
{
    if (IsValidPointer(m_dram))
        return;

    m_dram = new u16[EMU8000_DRAM_WORDS]();
    m_rom = new u16[EMU8000_ROM_WORDS]();
}

bool EMU8000::LoadROM(const u8* data, u32 size)
{
    static const u8 k_fill[2] = { 0xFF, 0xFF };
    AllocateMemory();
    m_rom_crc = 0;

    for (u32 stale = 0; (stale < 2) && (size == EMU8000_ROM_SIZE); stale++)
    {
        for (u32 i = 0; i < EMU8000_ROM_WORDS; i++)
            m_rom[i] = (i + stale) < EMU8000_ROM_WORDS ? read_u16_le(data + ((i + stale) * 2)) : 0xFFFF;

        if (is_valid_rom(m_rom))
        {
            m_rom_crc = CalculateCRC32(CalculateCRC32(0, data + (stale * 2), size - (stale * 2)), k_fill, stale * 2);
            return true;
        }
    }

    memset(m_rom, 0, EMU8000_ROM_SIZE);
    return false;
}

void EMU8000::Reset()
{
    memset(&m_state, 0, sizeof(m_state));

    for (int i = 0; i < EMU8000_VOICES; i++)
        m_state.voices[i].envelope[EMU8000_DCYSUSV] = 0x0080;

    m_state.config[k_emu8000_hwcf2] = 0x0020;

    if (m_enabled)
        memset(m_dram, 0, EMU8000_DRAM_SIZE);

    memset(m_dirty_pages, 1, sizeof(m_dirty_pages));
}

u16 EMU8000::Read(u16 port, u8 phase, u32& wait_slots)
{
    u64 slot = GetSlot(phase);
    CompleteTransfers(slot);

    if (((port & 0x0C00) != 0x0800) || (m_state.pointer != ((1 << 5) | k_emu8000_data_channel)))
        return Peek(port, phase);

    int type = (port & 0x02) != 0 ? EMU8000_STREAM_RIGHT_READ : EMU8000_STREAM_LEFT_READ;
    wait_slots = FinishTransfer(type, slot);
    u16 value = m_state.streams[type].data;
    m_state.streams[type].ready = FindTransferSlot(type, slot + wait_slots);
    return value;
}

u16 EMU8000::Peek(u16 port, u8 phase) const
{
    int channel = m_state.pointer & 0x1F;
    int index = m_state.pointer >> 5;
    bool high = (port & 0x02) != 0;
    int shift = high ? 16 : 0;
    const EMU8000_Voice& voice = m_state.voices[channel];

    switch (port & 0x0C00)
    {
        case 0x0400:
            return (u16)(GetSoundRegister(voice, index) >> shift);
        case 0x0800:
            if (index == 0)
                return (u16)((((u32)voice.control << 24) | voice.address) >> shift);

            if (index == 1)
                return (u16)(GetGlobalRegister(channel, GetSlot(phase)) >> shift);

            if (index < 4)
                return m_state.init[((index - 2) * 2) + (high ? 1 : 0)][channel];

            return voice.envelope[((index - 4) * 2) + (high ? 1 : 0)];
        default:
            if (high)
                return (u16)((phase << 8) | m_state.pointer);

            return index == 7 ? k_emu8000_id : voice.modulation[index];
    }
}

void EMU8000::Write(u16 port, u16 value, u8 phase, u32& wait_slots)
{
    int channel = m_state.pointer & 0x1F;
    int index = m_state.pointer >> 5;
    bool high = (port & 0x02) != 0;
    u64 slot = GetSlot(phase);
    EMU8000_Voice& voice = m_state.voices[channel];
    CompleteTransfers(slot);

    switch (port & 0x0C00)
    {
        case 0x0400:
            SetSoundRegister(voice, index, replace_half(GetSoundRegister(voice, index), high, value));
            break;
        case 0x0800:
            if (index == 0)
            {
                u32 address = replace_half(((u32)voice.control << 24) | voice.address, high, value);
                voice.address = address & k_emu8000_address_mask;
                voice.control = (u8)(address >> 24);
                RescheduleTransfers(slot);
            }
            else if ((index == 1) && (channel == k_emu8000_data_channel))
            {
                int type = high ? EMU8000_STREAM_RIGHT_WRITE : EMU8000_STREAM_LEFT_WRITE;
                wait_slots = FinishTransfer(type, slot);
                m_state.streams[type].data = value;
                m_state.streams[type].ready = FindTransferSlot(type, slot + wait_slots);
            }
            else if (index == 1)
                WriteGlobalRegister(channel, high, value);
            else if (index < 4)
                m_state.init[((index - 2) * 2) + (high ? 1 : 0)][channel] = value;
            else
                WriteEnvelope(voice, ((index - 4) * 2) + (high ? 1 : 0), value);
            break;
        default:
            if (high)
                m_state.pointer = (u8)value;
            else
                voice.modulation[index] = value;
            break;
    }
}

u32 EMU8000::GetSoundRegister(const EMU8000_Voice& voice, int index) const
{
    switch (index)
    {
        case 0:
            return ((u32)voice.pitch << 16) | voice.fraction;
        case 1:
            return ((u32)voice.pitch_target << 16) | ((u32)voice.reverb << 8) | voice.aux;
        case 2:
            return ((u32)voice.volume << 16) | voice.cutoff;
        case 3:
            return ((u32)voice.volume_target << 16) | voice.cutoff_target;
        case 6:
            return ((u32)voice.pan << 24) | voice.loop_start;
        case 7:
            return ((u32)voice.chorus << 24) | voice.loop_end;
        default:
            return voice.reserved[index - 4];
    }
}

void EMU8000::SetSoundRegister(EMU8000_Voice& voice, int index, u32 value)
{
    switch (index)
    {
        case 0:
            voice.pitch = (u16)(value >> 16);
            voice.fraction = (u16)value;
            break;
        case 1:
            voice.pitch_target = (u16)(value >> 16);
            voice.reverb = (u8)(value >> 8);
            voice.aux = (u8)value;
            break;
        case 2:
            voice.volume = (u16)(value >> 16);
            voice.cutoff = (u16)value;
            break;
        case 3:
            voice.volume_target = (u16)(value >> 16);
            voice.cutoff_target = (u16)value;
            break;
        case 6:
            voice.pan = (u8)(value >> 24);
            voice.loop_start = value & k_emu8000_address_mask;
            break;
        case 7:
            voice.chorus = (u8)(value >> 24);
            voice.loop_end = value & k_emu8000_address_mask;
            break;
        default:
            voice.reserved[index - 4] = value;
            break;
    }
}

u32 EMU8000::GetGlobalRegister(int channel, u64 slot) const
{
    u32 hwcf2 = m_state.config[k_emu8000_hwcf2];
    u32 hwcf3 = m_state.config[k_emu8000_hwcf3];
    int stream = channel - k_emu8000_stream_channel;

    if ((stream >= 0) && (stream < EMU8000_STREAM_COUNT))
        return m_state.streams[stream].address | (m_state.streams[stream].ready > slot ? 0x80000000 : 0);

    switch (channel)
    {
        case k_emu8000_data_channel:
            return m_state.streams[EMU8000_STREAM_LEFT_READ].data |
                ((u32)m_state.streams[EMU8000_STREAM_RIGHT_READ].data << 16);
        case k_emu8000_counter_channel:
            return (u32)(m_state.sample_counter & 0xFFFF) << 16;
        case k_emu8000_hwcf1:
            return 0x0058;
        case k_emu8000_hwcf2:
            return 0x0001 | ((hwcf2 >> 4) & 0x06) | ((hwcf3 & 0x04) << 4);
        case k_emu8000_hwcf3:
            return hwcf2 & 0x1F;
        default:
            return m_state.config[channel];
    }
}

void EMU8000::WriteGlobalRegister(int channel, bool high, u16 value)
{
    int stream = channel - k_emu8000_stream_channel;

    if ((stream >= 0) && (stream < EMU8000_STREAM_COUNT))
    {
        u32 address = replace_half(m_state.streams[stream].address, high, value);
        m_state.streams[stream].address = address & k_emu8000_address_mask;
    }
    else
        m_state.config[channel] = replace_half(m_state.config[channel], high, value);
}

void EMU8000::WriteEnvelope(EMU8000_Voice& voice, int index, u16 value)
{
    voice.envelope[index] = value;
}

u32 EMU8000::FinishTransfer(int type, u64 slot)
{
    u64 ready = m_state.streams[type].ready;

    if (ready == 0)
        return 0;

    CompleteTransfers(ready);
    return (u32)(ready - slot);
}

void EMU8000::CompleteTransfers(u64 slot)
{
    while (true)
    {
        int next = -1;

        for (int i = 0; i < EMU8000_STREAM_COUNT; i++)
        {
            u64 ready = m_state.streams[i].ready;

            if ((ready != 0) && (ready <= slot) && ((next < 0) || (ready < m_state.streams[next].ready)))
                next = i;
        }

        if (next < 0)
            return;

        EMU8000_Stream& stream = m_state.streams[next];

        if (next >= EMU8000_STREAM_LEFT_WRITE)
            WriteMemory(stream.address, stream.data);
        else
            stream.data = ReadMemory(stream.address);

        stream.address = (stream.address + 1) & k_emu8000_address_mask;
        stream.ready = 0;
    }
}

void EMU8000::RescheduleTransfers(u64 slot)
{
    for (int i = 0; i < EMU8000_STREAM_COUNT; i++)
    {
        if (m_state.streams[i].ready != 0)
            m_state.streams[i].ready = FindTransferSlot(i, slot);
    }
}

u64 EMU8000::FindTransferSlot(int type, u64 slot) const
{
    for (int i = 1; i <= EMU8000_VOICES; i++)
    {
        const EMU8000_Voice& voice = m_state.voices[(slot + i) % EMU8000_VOICES];

        if ((voice.control & 0x07) == (k_emu8000_transfer | type))
            return slot + i;
    }

    return 0;
}

void EMU8000::WriteMemory(u32 address, u16 value)
{
    if ((address < k_emu8000_dram_start) || (address >= k_emu8000_reserved_start))
        return;

    address &= EMU8000_DRAM_WORDS - 1;
    m_dram[address] = value;

    if (m_dirty_tracking)
        m_dirty_pages[(address * 2) >> EMU8000_PAGE_SHIFT] = 1;
}

void EMU8000::Sample(s16& left, s16& right)
{
    left = 0;
    right = 0;
    CompleteTransfers(GetSlot(0xFF));
    m_state.sample_counter++;
}

void EMU8000::SetDirtyTracking(bool enabled)
{
    if (enabled && !m_dirty_tracking)
        memset(m_dirty_pages, 1, sizeof(m_dirty_pages));

    m_dirty_tracking = enabled;
}

void EMU8000::ClearDirtyPages()
{
    memset(m_dirty_pages, 0, sizeof(m_dirty_pages));
}

void EMU8000::SaveState(std::ostream& stream)
{
    StateSerializer serializer(stream);
    Serialize(serializer);
}

void EMU8000::LoadState(std::istream& stream)
{
    StateSerializer serializer(stream);
    Serialize(serializer);
    SanitizeState();
}

void EMU8000::Serialize(StateSerializer& serializer)
{
    for (int i = 0; i < EMU8000_VOICES; i++)
    {
        EMU8000_Voice& voice = m_state.voices[i];
        G_SERIALIZE(serializer, voice.pitch);
        G_SERIALIZE(serializer, voice.fraction);
        G_SERIALIZE(serializer, voice.pitch_target);
        G_SERIALIZE(serializer, voice.reverb);
        G_SERIALIZE(serializer, voice.aux);
        G_SERIALIZE(serializer, voice.volume);
        G_SERIALIZE(serializer, voice.cutoff);
        G_SERIALIZE(serializer, voice.volume_target);
        G_SERIALIZE(serializer, voice.cutoff_target);
        G_SERIALIZE_ARRAY(serializer, voice.reserved, 2);
        G_SERIALIZE(serializer, voice.loop_start);
        G_SERIALIZE(serializer, voice.loop_end);
        G_SERIALIZE(serializer, voice.address);
        G_SERIALIZE(serializer, voice.pan);
        G_SERIALIZE(serializer, voice.chorus);
        G_SERIALIZE(serializer, voice.control);
        G_SERIALIZE_ARRAY(serializer, voice.envelope, EMU8000_ENVELOPE_REGISTER_COUNT);
        G_SERIALIZE_ARRAY(serializer, voice.modulation, EMU8000_MODULATION_REGISTER_COUNT);
        G_SERIALIZE(serializer, voice.volume_envelope.stage);
        G_SERIALIZE(serializer, voice.volume_envelope.hold);
        G_SERIALIZE(serializer, voice.volume_envelope.level);
        G_SERIALIZE(serializer, voice.modulation_envelope.stage);
        G_SERIALIZE(serializer, voice.modulation_envelope.hold);
        G_SERIALIZE(serializer, voice.modulation_envelope.level);
        G_SERIALIZE_ARRAY(serializer, voice.filter, 2);
    }

    for (int i = 0; i < EMU8000_STREAM_COUNT; i++)
    {
        G_SERIALIZE(serializer, m_state.streams[i].address);
        G_SERIALIZE(serializer, m_state.streams[i].data);
        G_SERIALIZE(serializer, m_state.streams[i].ready);
    }

    G_SERIALIZE_ARRAY(serializer, &m_state.init[0][0], EMU8000_INIT_ARRAYS * EMU8000_VOICES);
    G_SERIALIZE_ARRAY(serializer, m_state.config, EMU8000_VOICES);
    G_SERIALIZE(serializer, m_state.pointer);
    G_SERIALIZE(serializer, m_state.sample_counter);
    G_SERIALIZE_ARRAY(serializer, m_dram, EMU8000_DRAM_WORDS);
}

void EMU8000::SanitizeState()
{
    u64 last_slot = GetSlot(0xFF) + EMU8000_VOICES;

    for (int i = 0; i < EMU8000_VOICES; i++)
    {
        EMU8000_Voice& voice = m_state.voices[i];
        voice.loop_start &= k_emu8000_address_mask;
        voice.loop_end &= k_emu8000_address_mask;
        voice.address &= k_emu8000_address_mask;
        voice.volume_envelope.stage %= EMU8000_STAGE_COUNT;
        voice.modulation_envelope.stage %= EMU8000_STAGE_COUNT;
    }

    for (int i = 0; i < EMU8000_STREAM_COUNT; i++)
    {
        m_state.streams[i].address &= k_emu8000_address_mask;
        m_state.streams[i].ready = MIN(m_state.streams[i].ready, last_slot);
    }

    memset(m_dirty_pages, 1, sizeof(m_dirty_pages));
}
