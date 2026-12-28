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
#include "emu8000.h"
#include "audio_common.h"
#include "../common/byte_order.h"
#include "../common/state_serializer.h"
#include "../media/crc.h"

static const u32 k_emu8000_address_mask = 0xFFFFFF;
static const u16 k_emu8000_id = 0x000C;
static const u16 k_emu8000_rom_id[2] = { 0x314D, 0x474D };
static const int k_emu8000_hwcf4 = 9;
static const int k_emu8000_hwcf5 = 10;
static const int k_emu8000_hwcf6 = 13;
static const int k_emu8000_hwcf1 = 29;
static const int k_emu8000_hwcf2 = 30;
static const int k_emu8000_hwcf3 = 31;
static const int k_emu8000_stream_channel = 20;
static const int k_emu8000_data_channel = 26;
static const int k_emu8000_counter_channel = 27;
static const u8 k_emu8000_transfer = 0x04;
static const u8 k_emu8000_envelope_off = 0x80;
static const u16 k_emu8000_released = 0x8000;
static const u16 k_emu8000_delay_end = 0x8000;
static const u32 k_emu8000_full_attack = 0xFFFC << 8;
static const u32 k_emu8000_silence = 0xFFFF << 8;
static const s32 k_emu8000_filter_limit = 1 << 28;
static const s32 k_emu8000_mix_limit = 1 << 20;
static const s32 k_emu8000_equalizer_limit = 1 << 25;
static const int k_emu8000_hold_ticks = 127;
static const u32 k_emu8000_attack_scale = 1024;
static const u32 k_emu8000_decay_scale = 266;
static const double k_emu8000_pi = 3.14159265358979323846;
static const int k_emu8000_filter_shift = 24;
static const int k_emu8000_filter_fraction = 6;

static const u16 k_emu8000_effect_read = 0x8000;
static const int k_emu8000_effect_slots = 64;
static const int k_emu8000_sides = 2;
static const int k_emu8000_reverb_taps = 6;
static const int k_emu8000_bass_corner = 573;
static const int k_emu8000_treble_corners[2] = { 7424, 12797 };

static s32 scale_level(s32 sample, s32 level)
{
    return (s32)(((s64)sample * level) / 256);
}

static s32 filter_low(s32& history, s32 input, s32 corner)
{
    s32 step = (s32)(((s64)(input - history) * corner) >> 15);
    s32 output = history + step;
    history = output + step;
    return output;
}

static s32 get_shelf_gain(u16 word, bool boost)
{
    int high = (word >> 4) & 0x0F;
    int low = word & 0x0F;
    int amount = MIN(high, low);

    if (!boost)
        return MAX(256 - (amount * 32), 0);

    return 256 + (amount * (abs(high - low) == 4 ? 128 : 64));
}

static u32 replace_half(u32 previous, bool high, u16 value)
{
    return high ? (previous & 0x0000FFFF) | ((u32)value << 16) : (previous & 0xFFFF0000) | value;
}

static u16 get_rom_word(const u8* data, int index)
{
    return index < EMU8000_ROM_WORDS ? read_u16_le(data + (index * 2)) : 0xFFFF;
}

static u32 get_rate(u16 value)
{
    u32 rate = value & 0x7F;
    return rate < 32 ? rate : (16 + (rate & 0x0F)) << ((rate >> 4) - 1);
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
    InitTables();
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

int EMU8000::FindROM(const u8* data, u32 size)
{
    for (int stale = 0; (stale < 2) && (size == EMU8000_ROM_SIZE); stale++)
    {
        u16 checksum = get_rom_word(data, stale + 4);
        u16 sum = 0;

        for (int i = 0; i < EMU8000_ROM_WORDS; i++)
            sum += get_rom_word(data, stale + i);

        if ((get_rom_word(data, stale + 2) == k_emu8000_rom_id[0]) &&
            (get_rom_word(data, stale + 3) == k_emu8000_rom_id[1]) && (sum == checksum) &&
            ((u16)(checksum + get_rom_word(data, stale + 5)) == 0))
            return stale;
    }

    return -1;
}

bool EMU8000::LoadROM(const u8* data, u32 size)
{
    static const u8 k_fill[2] = { 0xFF, 0xFF };
    int stale = FindROM(data, size);
    AllocateMemory();

    if (stale < 0)
    {
        m_rom_crc = 0;
        memset(m_rom, 0, EMU8000_ROM_SIZE);
        return false;
    }

    for (int i = 0; i < EMU8000_ROM_WORDS; i++)
        m_rom[i] = get_rom_word(data, stale + i);

    m_rom_crc = CalculateCRC32(CalculateCRC32(0, data + (stale * 2), size - (stale * 2)), k_fill, stale * 2);
    return true;
}

void EMU8000::Reset()
{
    memset(&m_state, 0, sizeof(m_state));

    for (int i = 0; i < EMU8000_VOICES; i++)
        m_state.voices[i].envelope[EMU8000_DCYSUSV] = 0x0080;

    m_state.config[k_emu8000_hwcf2] = 0x0020;
    UpdateEffects();

    if (m_enabled)
        memset(m_dram, 0, EMU8000_DRAM_SIZE);

    memset(m_dirty_pages, 1, sizeof(m_dirty_pages));
}

u16 EMU8000::Read(u16 port, u8 phase, u32& wait_slots)
{
    u64 slot = GetSlot(phase);
    CompleteTransfers(slot);
    CommitLowWord(slot);

    if (((port & 0x0C00) != 0x0800) || (m_state.pointer != k_emu8000_data_pointer))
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

    if ((m_state.low_word_port != 0) && ((port & ~0x01) == m_state.low_word_port))
        return m_state.low_word;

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

    if (!high || (m_state.low_word_port != (port & ~0x02)))
        CommitLowWord(slot);

    if (IsDoubleRegister(port))
    {
        if (!high)
        {
            m_state.low_word = value;
            m_state.low_word_port = port;
            return;
        }

        u16 low = m_state.low_word_port != 0 ? m_state.low_word : (u16)GetDoubleRegister(port);
        m_state.low_word_port = 0;
        SetDoubleRegister(port, ((u32)value << 16) | low, slot);
        return;
    }

    if ((port & 0x0C00) == 0x0C00)
    {
        if (high)
            m_state.pointer = (u8)value;
        else
            voice.modulation[index] = value;
    }
    else if (m_state.pointer == k_emu8000_data_pointer)
    {
        int type = high ? EMU8000_STREAM_RIGHT_WRITE : EMU8000_STREAM_LEFT_WRITE;
        wait_slots = FinishTransfer(type, slot);
        m_state.streams[type].data = value;
        m_state.streams[type].ready = FindTransferSlot(type, slot + wait_slots);
    }
    else if (index == 1)
        m_state.config[channel] = replace_half(m_state.config[channel], high, value);
    else if (index < 4)
    {
        m_state.init[((index - 2) * 2) + (high ? 1 : 0)][channel] = value;
        UpdateEffects();
    }
    else
        WriteEnvelope(voice, ((index - 4) * 2) + (high ? 1 : 0), value);
}

bool EMU8000::IsDoubleRegister(u16 port) const
{
    int bank = port & 0x0C00;
    int index = m_state.pointer >> 5;
    return (bank == 0x0400) || ((bank == 0x0800) && ((index == 0) ||
        ((index == 1) && ((m_state.pointer & 0x1F) < k_emu8000_data_channel))));
}

u32 EMU8000::GetDoubleRegister(u16 port) const
{
    int channel = m_state.pointer & 0x1F;
    int index = m_state.pointer >> 5;
    const EMU8000_Voice& voice = m_state.voices[channel];

    if ((port & 0x0C00) == 0x0400)
        return GetSoundRegister(voice, index);

    return index == 0 ? ((u32)voice.control << 24) | voice.address : GetGlobalRegister(channel, 0);
}

void EMU8000::SetDoubleRegister(u16 port, u32 value, u64 slot)
{
    int channel = m_state.pointer & 0x1F;
    int index = m_state.pointer >> 5;
    int stream = channel - k_emu8000_stream_channel;
    EMU8000_Voice& voice = m_state.voices[channel];

    if ((port & 0x0C00) == 0x0400)
        SetSoundRegister(voice, index, value);
    else if (index == 0)
    {
        voice.address = value & k_emu8000_address_mask;
        voice.control = (u8)(value >> 24);
        RescheduleTransfers(slot);
    }
    else if ((stream >= 0) && (stream < EMU8000_STREAM_COUNT))
        m_state.streams[stream].address = value & k_emu8000_address_mask;
    else
        m_state.config[channel] = value;
}

void EMU8000::CommitLowWord(u64 slot)
{
    u16 port = m_state.low_word_port;
    m_state.low_word_port = 0;

    if (port != 0)
        SetDoubleRegister(port, replace_half(GetDoubleRegister(port), false, m_state.low_word), slot);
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

void EMU8000::WriteEnvelope(EMU8000_Voice& voice, int index, u16 value)
{
    u16 previous = voice.envelope[EMU8000_DCYSUSV];
    bool plain = (index == EMU8000_ATKHLDV) || (index == EMU8000_ATKHLD) || (index == EMU8000_DCYSUS);
    voice.envelope[index] = plain ? value & ~k_emu8000_envelope_off : value;

    if (index == EMU8000_DCYSUSV)
    {
        if ((value & k_emu8000_released) != 0)
            ReleaseEnvelope(voice.volume_envelope);
        else if (((previous & k_emu8000_envelope_off) != 0) && ((value & k_emu8000_envelope_off) == 0))
        {
            voice.volume_envelope.stage = EMU8000_STAGE_DELAY;
            voice.modulation_envelope.stage = EMU8000_STAGE_DELAY;
        }
    }
    else if (index == EMU8000_DCYSUS)
    {
        if ((value & k_emu8000_released) != 0)
            ReleaseEnvelope(voice.modulation_envelope);
    }
    else if ((index == EMU8000_ATKHLDV) && ((value & k_emu8000_released) == 0))
        voice.volume_envelope.stage = EMU8000_STAGE_DELAY;
    else if ((index == EMU8000_ATKHLD) && ((value & k_emu8000_released) == 0))
        voice.modulation_envelope.stage = EMU8000_STAGE_DELAY;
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

void EMU8000::PokeDRAM(u32 address, u8 value)
{
    u32 word = k_emu8000_dram_start + (address / 2);
    int shift = (address & 0x01) * 8;
    WriteMemory(word, (u16)((ReadMemory(word) & ~(0xFF << shift)) | (value << shift)));
}

void EMU8000::Sample(s16 fm_left, s16 fm_right, s16& left, s16& right)
{
    EMU8000_Voice& clocked = m_state.voices[m_state.sample_counter % EMU8000_VOICES];
    s32 mix_left = 0;
    s32 mix_right = 0;
    s32 reverb = 0;
    s32 chorus = 0;

    if ((clocked.envelope[EMU8000_DCYSUSV] & k_emu8000_envelope_off) == 0)
        ClockEnvelopes(clocked);

    for (int i = 0; i < EMU8000_VOICES; i++)
    {
        EMU8000_Voice& voice = m_state.voices[i];

        if ((voice.control & k_emu8000_transfer) != 0)
            continue;

        if (voice.address >= k_emu8000_reserved_start)
        {
            s32 fm = (voice.address & 0x10) != 0 ? fm_right : fm_left;
            reverb += scale_level(fm, voice.reverb);
            chorus += scale_level(fm, voice.chorus);
            SlewVoice(voice);
            Advance(voice);
            continue;
        }

        s32 sample = SampleVoice(voice);

        if (sample == 0)
            continue;

        reverb += scale_level(sample, voice.reverb);
        chorus += scale_level(sample, voice.chorus);
        mix_left += (sample * voice.pan) >> 8;
        mix_right += (sample * (0xFF - voice.pan)) >> 8;
    }

    if (m_effect_reads == 0)
        ClearDelay();
    else if (m_effect_reads < k_emu8000_effect_slots)
    {
        SampleChorus(chorus, mix_left, mix_right);
        SampleReverb(reverb, mix_left, mix_right);
    }

    mix_left = Equalize(0, mix_left);
    mix_right = Equalize(1, mix_right);

    bool audible = (m_state.config[k_emu8000_hwcf3] & 0x04) != 0;
    left = audible ? clamp_s16(mix_left / 2) : 0;
    right = audible ? clamp_s16(mix_right / 2) : 0;
    CompleteTransfers(GetSlot(0xFF));
    m_state.sample_counter++;
}

void EMU8000::ClockEnvelopes(EMU8000_Voice& voice)
{
    ClockEnvelope(voice.volume_envelope, &voice.envelope[EMU8000_ENVVOL]);
    ClockEnvelope(voice.modulation_envelope, &voice.envelope[EMU8000_ENVVAL]);
    ClockLFO(voice.envelope[EMU8000_LFO1VAL], (u8)voice.modulation[EMU8000_TREMFRQ]);
    ClockLFO(voice.envelope[EMU8000_LFO2VAL], (u8)voice.modulation[EMU8000_FM2FRQ2]);
    UpdateTargets(voice);
}

void EMU8000::ClockEnvelope(EMU8000_Envelope& envelope, u16* registers)
{
    u16 attack_hold = registers[EMU8000_ATKHLDV];
    u16 decay_sustain = registers[EMU8000_DCYSUSV];

    if (envelope.stage == EMU8000_STAGE_DELAY)
    {
        envelope.level = 0;

        if (registers[EMU8000_ENVVOL] < k_emu8000_delay_end)
        {
            registers[EMU8000_ENVVOL]++;
            return;
        }

        envelope.level = (u32)(registers[EMU8000_ENVVOL] & 0x3FFF) << 10;
        envelope.stage = EMU8000_STAGE_ATTACK;
    }

    if (envelope.stage == EMU8000_STAGE_ATTACK)
    {
        envelope.level += get_rate(attack_hold) * k_emu8000_attack_scale;

        if (envelope.level < k_emu8000_full_attack)
            return;

        envelope.level = 0;
        envelope.hold = (u16)((0x7F - ((attack_hold >> 8) & 0x7F)) * k_emu8000_hold_ticks);
        envelope.stage = EMU8000_STAGE_HOLD;
    }

    if (envelope.stage == EMU8000_STAGE_HOLD)
    {
        if (envelope.hold > 0)
        {
            envelope.hold--;
            return;
        }

        envelope.stage = EMU8000_STAGE_DECAY;
    }

    u32 sustain = (decay_sustain >> 8) & 0x7F;
    u32 target = sustain == 0 ? k_emu8000_silence : (0x7F - sustain) << 17;

    if (envelope.level < target)
        envelope.level = MIN(envelope.level + (get_rate(decay_sustain) * k_emu8000_decay_scale), target);
}

void EMU8000::ClockLFO(u16& value, u8 frequency)
{
    if (value < k_emu8000_delay_end)
        value++;
    else
        value = k_emu8000_delay_end | ((value + frequency) & 0x7FFF);
}

s32 EMU8000::GetLFO(u16 value) const
{
    if (value < k_emu8000_delay_end)
        return 0;

    s32 phase = value & 0x7FFF;

    if (phase >= 0x6000)
        return (phase - 0x8000) * 4;

    return phase >= 0x2000 ? (0x4000 - phase) * 4 : phase * 4;
}

void EMU8000::ReleaseEnvelope(EMU8000_Envelope& envelope)
{
    envelope.level = (u32)GetAttenuation(envelope) << 8;
    envelope.stage = EMU8000_STAGE_DECAY;
}

u16 EMU8000::GetAttenuation(const EMU8000_Envelope& envelope) const
{
    u32 level = envelope.level >> 8;

    if ((envelope.stage == EMU8000_STAGE_HOLD) || (envelope.stage == EMU8000_STAGE_DECAY))
        return (u16)level;

    if ((envelope.stage == EMU8000_STAGE_DELAY) || (level == 0))
        return 0xFFFF;

    int exponent = 15;

    while (level < 0x8000)
    {
        level <<= 1;
        exponent--;
    }

    return (u16)MIN(0x10000 - ((exponent << 12) + m_logarithm[(level & 0x7FFF) >> 7]), 0xFFFF);
}

void EMU8000::UpdateTargets(EMU8000_Voice& voice)
{
    u16 filter_attenuation = voice.modulation[EMU8000_IFATN];
    s32 lfo1 = GetLFO(voice.envelope[EMU8000_LFO1VAL]);
    s32 lfo2 = GetLFO(voice.envelope[EMU8000_LFO2VAL]);
    s32 envelope = 0xFFFF - GetAttenuation(voice.modulation_envelope);
    s32 pitch = voice.modulation[EMU8000_IP] + (((s8)(voice.modulation[EMU8000_PEFE] >> 8) * envelope) >> 11) +
        (((s8)(voice.modulation[EMU8000_FMMOD] >> 8) * lfo1) >> 10) +
        (((s8)(voice.modulation[EMU8000_FM2FRQ2] >> 8) * lfo2) >> 10);
    u16 attenuation = GetAttenuation(voice.volume_envelope);
    s32 volume = 0xFFFF - ((filter_attenuation & 0xFF) << 8) - attenuation +
        (((s8)(voice.modulation[EMU8000_TREMFRQ] >> 8) * lfo1) >> 9);
    s32 cutoff = (filter_attenuation & 0xFF00) + (((s8)voice.modulation[EMU8000_PEFE] * envelope) >> 7) +
        (((s8)voice.modulation[EMU8000_FMMOD] * lfo1) >> 7);
    voice.pitch_target = GetLinear(pitch);
    voice.volume_target = attenuation == 0xFFFF ? 0 : GetLinear(volume);
    voice.cutoff_target = (u16)CLAMP(cutoff, 0, 0xFFFF);
}

u16 EMU8000::GetLinear(s32 value) const
{
    if (value <= 0)
        return 0;

    value = MIN(value, 0xFFFF);
    return m_exponential[value & 0x0FFF] >> (15 - (value >> 12));
}

void EMU8000::Slew(u16& current, u16 target)
{
    s32 difference = (s32)target - current;
    current = (u16)(current + ((difference + (difference > 0 ? 15 : -15)) / 16));
}

void EMU8000::SlewVoice(EMU8000_Voice& voice)
{
    Slew(voice.pitch, voice.pitch_target);
    Slew(voice.volume, voice.volume_target);
    Slew(voice.cutoff, voice.cutoff_target);
}

s32 EMU8000::SampleVoice(EMU8000_Voice& voice)
{
    SlewVoice(voice);

    if (voice.volume == 0)
    {
        voice.filter[0] = 0;
        voice.filter[1] = 0;
        Advance(voice);
        return 0;
    }

    s32 sample = Filter(voice, Interpolate(voice));
    Advance(voice);
    return (s32)(((s64)sample * voice.volume) >> 16);
}

s32 EMU8000::Interpolate(const EMU8000_Voice& voice) const
{
    const s16* weights = m_interpolation[voice.fraction >> 8];
    s32 sum = 0;

    for (int i = 0; i < 4; i++)
        sum += (s16)ReadMemory((voice.address + i) & k_emu8000_address_mask) * weights[i];

    return sum >> 14;
}

s32 EMU8000::Filter(EMU8000_Voice& voice, s32 sample)
{
    int resonance = voice.control >> 4;
    int cutoff = voice.cutoff >> 8;
    s32 input = (s32)(((s64)sample * m_filter_gain[resonance]) >> (16 - k_emu8000_filter_fraction));

    if ((resonance == 0) && (cutoff == 0xFF))
    {
        voice.filter[0] = 0;
        voice.filter[1] = input;
        return sample;
    }

    const s32* coefficients = m_filter[resonance][cutoff];
    s64 difference = input - voice.filter[1];
    s32 band = (s32)((((s64)coefficients[0] * voice.filter[0]) + (coefficients[1] * difference)) >>
        k_emu8000_filter_shift);
    s32 low = voice.filter[1] + (s32)((((s64)coefficients[1] * voice.filter[0]) + (coefficients[2] * difference)) >>
        k_emu8000_filter_shift);
    voice.filter[0] = (2 * band) - voice.filter[0];
    voice.filter[1] = (2 * low) - voice.filter[1];
    return low >> k_emu8000_filter_fraction;
}

void EMU8000::Advance(EMU8000_Voice& voice)
{
    u32 position = voice.fraction + ((u32)voice.pitch << 2);
    voice.fraction = (u16)position;
    voice.address = (voice.address + (position >> 16)) & k_emu8000_address_mask;

    if ((voice.address >= voice.loop_end) && (voice.loop_end > voice.loop_start))
        voice.address = voice.loop_start + ((voice.address - voice.loop_start) % (voice.loop_end - voice.loop_start));
}

void EMU8000::ClearDelay()
{
    for (int i = 0; i < k_emu8000_effect_slots; i++)
        GetDelayWord(GetEffectAddress(i)) = 0;

    m_state.reverb_input = 0;
    m_state.reverb_output[0] = 0;
    m_state.reverb_output[1] = 0;
}

void EMU8000::SampleChorus(s32 input, s32& left, s32& right)
{
    m_state.chorus_phase = (m_state.chorus_phase + m_state.config[k_emu8000_hwcf5]) & 0xFFFFFF;
    s32 delayed_left = ReadChorus(m_state.chorus_phase, 0);
    s32 delayed_right = ReadChorus(m_state.chorus_phase + (m_state.config[k_emu8000_hwcf6] << 8),
        m_state.config[k_emu8000_hwcf4]);
    GetDelayWord(GetEffectAddress(38)) = clamp_s16(input + scale_level(delayed_left, GetEffectLevel(36)));
    left += delayed_left;
    right += delayed_right;
}

s32 EMU8000::ReadChorus(u32 phase, u32 offset) const
{
    s32 triangle = (s32)((phase & 0xFFFFFF) >> 8);
    triangle = triangle < 0x8000 ? triangle : 0xFFFF - triangle;
    u32 position = (((u32)triangle * GetEffectLevel(49)) >> 7) + offset;
    u32 address = (position >> 8) + (u32)m_state.sample_counter;
    s32 previous = m_state.delay[address & (EMU8000_DELAY_WORDS - 1)];
    s32 next = m_state.delay[(address + 1) & (EMU8000_DELAY_WORDS - 1)];
    return previous + scale_level(next - previous, position & 0xFF);
}

void EMU8000::SampleReverb(s32 input, s32& left, s32& right)
{
    static const u8 k_tap_reads[k_emu8000_reverb_taps][k_emu8000_sides] =
        { { 4, 5 }, { 1, 3 }, { 12, 13 }, { 16, 17 }, { 20, 21 }, { 2, 63 } };
    static const u8 k_tap_levels[k_emu8000_reverb_taps][k_emu8000_sides] =
        { { 4, 5 }, { 8, 9 }, { 12, 13 }, { 16, 17 }, { 20, 21 }, { 24, 25 } };
    s32 taps[k_emu8000_sides] = { 0, 0 };

    for (int i = 0; i < k_emu8000_reverb_taps; i++)
    {
        for (int side = 0; side < k_emu8000_sides; side++)
            taps[side] += GetDelayWord(GetEffectAddress(k_tap_reads[i][side])) * (GetEffectLevel(k_tap_levels[i][side]) & 0x0F);
    }

    s32 first_end = GetDelayWord(GetEffectAddress(12));
    m_state.reverb_input += scale_level(input - m_state.reverb_input, GetEffectLevel(1) + 1);

    s32 sample = SampleAllpass(13, 19, GetDiffusion(19), scale_level(first_end, GetEffectLevel(2)));
    sample = SampleDelay(17, 22, sample);
    sample = SampleAllpass(16, 23, GetDiffusion(23), sample);
    sample = SampleDelay(21, 26, sample);
    s32 second_end = SampleAllpass(20, 27, GetDiffusion(27), sample);

    sample = SampleDelay(0, 6, scale_level(m_state.reverb_input, GetEffectLevel(3)));
    sample = SampleAllpass(60, 34, 128, sample);
    sample = SampleAllpass(63, 35, 128, sample);

    sample = SampleAllpass(1, 7, GetDiffusion(7), sample + scale_level(second_end, GetEffectLevel(63)));
    sample = SampleDelay(2, 10, sample);
    sample = SampleAllpass(3, 11, GetDiffusion(11), sample);
    sample = SampleDelay(4, 14, sample);
    sample = SampleAllpass(5, 15, GetDiffusion(15), sample);
    SampleDelay(12, 18, sample);

    s32 ends[k_emu8000_sides] = { first_end, second_end };
    s32 outputs[k_emu8000_sides];

    for (int side = 0; side < k_emu8000_sides; side++)
    {
        s32 output = (taps[side] / 16) + scale_level(ends[side], GetEffectLevel(32 + side));
        s32& history = m_state.reverb_output[side];
        history = output + scale_level(history - output, GetEffectLevel(30 + side));
        outputs[side] = history;
    }

    left += outputs[0];
    right += outputs[1];
}

s32 EMU8000::SampleDelay(int read, int write, s32 input)
{
    s32 output = GetDelayWord(GetEffectAddress(read));
    GetDelayWord(GetEffectAddress(write)) = clamp_s16(input);
    return output;
}

s32 EMU8000::SampleAllpass(int read, int write, s32 gain, s32 input)
{
    s32 delayed = GetDelayWord(GetEffectAddress(read));
    s16 stored = clamp_s16(input + scale_level(delayed, gain));
    GetDelayWord(GetEffectAddress(write)) = stored;
    return delayed - scale_level(stored, gain);
}

void EMU8000::UpdateEffects()
{
    static const u8 k_slots[3] = { 48, 41, 54 };

    for (int i = 0; i < 3; i++)
    {
        u8 slot = k_slots[i];
        u16 word = GetEffectWord(slot);
        m_equalizer_gain[i] = get_shelf_gain(word, ((word & 0x1000) != 0) == (i > 0)) - 256;
    }

    m_effect_reads = 0;

    for (int i = 0; i < k_emu8000_effect_slots; i++)
    {
        if ((GetEffectWord(i) & k_emu8000_effect_read) != 0)
            m_effect_reads++;
    }
}

s32 EMU8000::Equalize(int side, s32 sample)
{
    s32* history = m_state.equalizer[side];
    s32 input = CLAMP(sample, -k_emu8000_mix_limit, k_emu8000_mix_limit) * 16;
    s32 output = input + scale_level(filter_low(history[0], input, k_emu8000_bass_corner), m_equalizer_gain[0]);

    for (int i = 0; i < 2; i++)
    {
        s32 high = output - filter_low(history[i + 1], output, k_emu8000_treble_corners[i]);
        output += scale_level(high, m_equalizer_gain[i + 1]);
    }

    return output / 16;
}

void EMU8000::InitTables()
{
    for (int i = 0; i < 4096; i++)
        m_exponential[i] = (u16)(32768.0 * pow(2.0, i / 4096.0) + 0.5);

    for (int i = 0; i < 256; i++)
    {
        double t = i / 256.0;
        m_logarithm[i] = (u16)(4096.0 * log(1.0 + t) / log(2.0) + 0.5);
        m_interpolation[i][0] = (s16)floor(((-0.5 * t) + (t * t) - (0.5 * t * t * t)) * 16384.0 + 0.5);
        m_interpolation[i][2] = (s16)floor(((0.5 * t) + (2.0 * t * t) - (1.5 * t * t * t)) * 16384.0 + 0.5);
        m_interpolation[i][3] = (s16)floor(((-0.5 * t * t) + (0.5 * t * t * t)) * 16384.0 + 0.5);
        m_interpolation[i][1] = 16384 - m_interpolation[i][0] - m_interpolation[i][2] - m_interpolation[i][3];
    }

    for (int i = 0; i < 16; i++)
    {
        double decibels = i * 24.0 / 15.0;
        double damping = sqrt(2.0) * pow(10.0, -decibels / 20.0);
        m_filter_gain[i] = (s32)(65536.0 * pow(10.0, -decibels / 40.0) + 0.5);

        for (int j = 0; j < 256; j++)
        {
            double frequency = 125.0 * pow(2.0, j * 6.0 / 255.0);
            double g = tan(k_emu8000_pi * frequency / GDOX_AUDIO_SAMPLE_RATE);
            double scale = (1 << k_emu8000_filter_shift) / (1.0 + (g * (g + damping)));
            m_filter[i][j][0] = (s32)(scale + 0.5);
            m_filter[i][j][1] = (s32)(scale * g + 0.5);
            m_filter[i][j][2] = (s32)(scale * g * g + 0.5);
        }
    }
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
    G_SERIALIZE(serializer, m_state.low_word);
    G_SERIALIZE(serializer, m_state.low_word_port);
    G_SERIALIZE(serializer, m_state.chorus_phase);
    G_SERIALIZE(serializer, m_state.reverb_input);
    G_SERIALIZE_ARRAY(serializer, m_state.reverb_output, 2);
    G_SERIALIZE_ARRAY(serializer, &m_state.equalizer[0][0], 6);
    G_SERIALIZE_ARRAY(serializer, m_state.delay, EMU8000_DELAY_WORDS);
    G_SERIALIZE(serializer, m_state.sample_counter);
    G_SERIALIZE_ARRAY(serializer, m_dram, EMU8000_DRAM_WORDS);

    u32 rom_crc = m_rom_crc;
    G_SERIALIZE(serializer, rom_crc);

    if (rom_crc != m_rom_crc)
        Log("State made with a different AWE32 ROM: %08X, loaded %08X", rom_crc, m_rom_crc);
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
        voice.volume_envelope.level = MIN(voice.volume_envelope.level, k_emu8000_silence);
        voice.modulation_envelope.stage %= EMU8000_STAGE_COUNT;
        voice.modulation_envelope.level = MIN(voice.modulation_envelope.level, k_emu8000_silence);

        for (int j = 0; j < 2; j++)
            voice.filter[j] = CLAMP(voice.filter[j], -k_emu8000_filter_limit, k_emu8000_filter_limit);
    }

    m_state.reverb_input = CLAMP(m_state.reverb_input, -k_emu8000_mix_limit, k_emu8000_mix_limit);

    for (int i = 0; i < k_emu8000_sides; i++)
    {
        s32& output = m_state.reverb_output[i];
        output = CLAMP(output, -k_emu8000_mix_limit, k_emu8000_mix_limit);

        for (int j = 0; j < 3; j++)
        {
            s32& history = m_state.equalizer[i][j];
            history = CLAMP(history, -k_emu8000_equalizer_limit, k_emu8000_equalizer_limit);
        }
    }

    for (int i = 0; i < EMU8000_STREAM_COUNT; i++)
    {
        m_state.streams[i].address &= k_emu8000_address_mask;
        m_state.streams[i].ready = MIN(m_state.streams[i].ready, last_slot);
    }

    if ((m_state.low_word_port != 0x0620) && (m_state.low_word_port != 0x0A20))
        m_state.low_word_port = 0;

    m_state.chorus_phase &= 0xFFFFFF;
    UpdateEffects();

    memset(m_dirty_pages, 1, sizeof(m_dirty_pages));
}
