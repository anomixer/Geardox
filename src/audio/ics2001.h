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

#ifndef ICS2001_H
#define ICS2001_H

#include <iostream>
#include "../common/common.h"

#define ICS2001_FIFO_SIZE 16

class StateSerializer;
class TraceLogger;

class ICS2001
{
public:
    struct ICS2001_State
    {
        u8 fifo[ICS2001_FIFO_SIZE];
        u8 fifo_index;
        u8 fifo_count;
        u8 dac;
        bool running;
        u32 low_clocks;
        u32 phase;
        s64 level_sum;
        u32 level_clocks;
    };

public:
    ICS2001();
    ~ICS2001();
    void SetTraceLogger(TraceLogger* trace_logger);
    void SetTraceClocks(const u64* clocks);
    void Reset();
    void SetSelect(bool select, u8 data);
    void Clock(u32 clocks);
    s16 Sample();
    bool IsBusy(u64 clocks) const;
    u64 GetBusyStableUntil(u64 clocks) const;
    u32 GetClocksToTick() const;
    ICS2001_State* GetState();
    void SaveState(std::ostream& stream);
    void LoadState(std::istream& stream);

private:
    void Push(u8 data);
    void Tick(u32 elapsed);
    void Stop(u32 elapsed);
    NO_INLINE void TraceEvent(u8 event, u8 value, u32 elapsed);
    void Serialize(StateSerializer& serializer);
    void SanitizeState();

private:
    ICS2001_State m_state;
    TraceLogger* m_trace_logger;
    const u64* m_trace_clocks;
};

#include "ics2001_inline.h"

#endif /* ICS2001_H */
