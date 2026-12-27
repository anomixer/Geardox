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

#include "ics2001.h"
#include "../common/trace_logger.h"
#include "../common/state_serializer.h"

ICS2001::ICS2001()
{
    m_trace_logger = TraceLogger::GetDisabled();
    InitPointer(m_trace_clocks);
    Reset();
}

ICS2001::~ICS2001()
{
}

void ICS2001::SetTraceLogger(TraceLogger* trace_logger)
{
    m_trace_logger = TraceLogger::Resolve(trace_logger);
}

void ICS2001::SetTraceClocks(const u64* clocks)
{
    m_trace_clocks = clocks;
}

void ICS2001::Reset()
{
    memset(&m_state, 0, sizeof(m_state));
    m_state.dac = 0x80;
    m_state.running = true;
}

void ICS2001::SetSelect(bool select, u8 data)
{
    bool selected = m_state.running && (m_state.low_clocks == 0);

    if (select == selected)
        return;

    if (!select)
    {
        if (m_state.running)
            m_state.low_clocks = k_ics2001_shutdown_clocks;

        return;
    }

    if (!m_state.running && unlikely(m_trace_logger->IsEventEnabled(TRACE_PARALLEL, TRACE_PARALLEL_DSS_POWER)))
        TraceEvent(TRACE_PARALLEL_DSS_POWER, 1, 0);

    m_state.running = true;
    m_state.low_clocks = 0;
    Push(data);
}

void ICS2001::Push(u8 data)
{
    bool full = m_state.fifo_count == ICS2001_FIFO_SIZE;

    if (!full)
    {
        if (m_state.fifo_count == 0)
            m_state.dac = data;

        m_state.fifo[(m_state.fifo_index + m_state.fifo_count) % ICS2001_FIFO_SIZE] = data;
        m_state.fifo_count++;
    }

    u8 event = full ? TRACE_PARALLEL_DSS_DROP : TRACE_PARALLEL_DSS_SAMPLE;

    if (unlikely(m_trace_logger->IsEventEnabled(TRACE_PARALLEL, event)))
        TraceEvent(event, data, 0);
}

void ICS2001::Tick(u32 elapsed)
{
    m_state.phase -= GDOX_MACHINE_CLOCK_RATE;

    if (m_state.fifo_count == 0)
        return;

    bool full = m_state.fifo_count == ICS2001_FIFO_SIZE;
    m_state.fifo_index = (m_state.fifo_index + 1) % ICS2001_FIFO_SIZE;
    m_state.fifo_count--;

    if (m_state.fifo_count != 0)
        m_state.dac = m_state.fifo[m_state.fifo_index];

    if (!full && (m_state.fifo_count != 0))
        return;

    u8 event = full ? TRACE_PARALLEL_DSS_READY : TRACE_PARALLEL_DSS_EMPTY;

    if (unlikely(m_trace_logger->IsEventEnabled(TRACE_PARALLEL, event)))
        TraceEvent(event, m_state.dac, elapsed);
}

void ICS2001::Stop(u32 elapsed)
{
    m_state.running = false;
    m_state.low_clocks = 0;
    m_state.fifo_count = 0;
    m_state.dac = 0;
    m_state.phase = 0;

    if (unlikely(m_trace_logger->IsEventEnabled(TRACE_PARALLEL, TRACE_PARALLEL_DSS_POWER)))
        TraceEvent(TRACE_PARALLEL_DSS_POWER, 0, elapsed);
}

void ICS2001::TraceEvent(u8 event, u8 value, u32 elapsed)
{
    GDOX_Trace_Entry* entry = m_trace_logger->Begin(TRACE_PARALLEL, event, *m_trace_clocks + elapsed);
    entry->parallel.value = value;
    entry->parallel.data = m_state.fifo_count;
}

bool ICS2001::IsBusy(u64 clocks) const
{
    if (!m_state.running || ((m_state.low_clocks != 0) && (clocks >= m_state.low_clocks)))
        return true;

    return (m_state.fifo_count == ICS2001_FIFO_SIZE) && (clocks < GetClocksToTick());
}

u64 ICS2001::GetBusyStableUntil(u64 clocks) const
{
    u64 shutdown = m_state.low_clocks != 0 ? m_state.low_clocks : GDOX_NO_EVENT;

    if (!m_state.running || (clocks >= shutdown))
        return GDOX_NO_EVENT;

    return IsBusy(clocks) ? MIN(shutdown, (u64)GetClocksToTick()) : shutdown;
}

void ICS2001::SaveState(std::ostream& stream)
{
    StateSerializer serializer(stream);
    Serialize(serializer);
}

void ICS2001::LoadState(std::istream& stream)
{
    StateSerializer serializer(stream);
    Serialize(serializer);
    SanitizeState();
}

void ICS2001::Serialize(StateSerializer& serializer)
{
    G_SERIALIZE_ARRAY(serializer, m_state.fifo, ICS2001_FIFO_SIZE);
    G_SERIALIZE(serializer, m_state.fifo_index);
    G_SERIALIZE(serializer, m_state.fifo_count);
    G_SERIALIZE(serializer, m_state.dac);
    G_SERIALIZE(serializer, m_state.running);
    G_SERIALIZE(serializer, m_state.low_clocks);
    G_SERIALIZE(serializer, m_state.phase);
    G_SERIALIZE(serializer, m_state.level_sum);
    G_SERIALIZE(serializer, m_state.level_clocks);
}

void ICS2001::SanitizeState()
{
    m_state.fifo_index %= ICS2001_FIFO_SIZE;
    m_state.fifo_count = MIN(m_state.fifo_count, (u8)ICS2001_FIFO_SIZE);
    m_state.low_clocks = MIN(m_state.low_clocks, k_ics2001_shutdown_clocks);
    m_state.phase %= GDOX_MACHINE_CLOCK_RATE;

    if (!m_state.running)
    {
        m_state.low_clocks = 0;
        m_state.fifo_count = 0;
        m_state.phase = 0;
    }

    m_state.level_clocks = MIN(m_state.level_clocks, (u32)(GDOX_MACHINE_CLOCK_RATE / GDOX_AUDIO_SAMPLE_RATE));
    s64 limit = (s64)m_state.level_clocks * 32768;
    m_state.level_sum = CLAMP(m_state.level_sum, -limit, limit);
}
