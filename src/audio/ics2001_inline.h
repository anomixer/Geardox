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

#ifndef ICS2001_INLINE_H
#define ICS2001_INLINE_H

#include "ics2001.h"

static const u32 k_ics2001_sample_rate = 7000;
static const u32 k_ics2001_shutdown_clocks = (GDOX_MACHINE_CLOCK_RATE + 9999) / 10000;

INLINE ICS2001::ICS2001_State* ICS2001::GetState()
{
    return &m_state;
}

INLINE u32 ICS2001::GetClocksToTick() const
{
    return (GDOX_MACHINE_CLOCK_RATE - m_state.phase + k_ics2001_sample_rate - 1) / k_ics2001_sample_rate;
}

INLINE void ICS2001::Clock(u32 clocks)
{
    u32 total = clocks;
    m_state.level_clocks += clocks;

    while (m_state.running && (clocks > 0))
    {
        u32 step = MIN(clocks, GetClocksToTick());

        if (m_state.low_clocks != 0)
            step = MIN(step, m_state.low_clocks);

        m_state.level_sum += (s64)((m_state.dac - 128) * 256) * step;
        m_state.phase += step * k_ics2001_sample_rate;
        clocks -= step;

        if (m_state.low_clocks == step)
        {
            Stop(total - clocks);
            return;
        }

        if (m_state.low_clocks != 0)
            m_state.low_clocks -= step;

        if (m_state.phase >= GDOX_MACHINE_CLOCK_RATE)
            Tick(total - clocks);
    }
}

INLINE s16 ICS2001::Sample()
{
    s16 sample = m_state.level_clocks != 0 ? (s16)(m_state.level_sum / m_state.level_clocks) : 0;
    m_state.level_sum = 0;
    m_state.level_clocks = 0;
    return sample;
}

#endif /* ICS2001_INLINE_H */
