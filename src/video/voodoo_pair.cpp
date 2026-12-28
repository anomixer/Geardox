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
#include "voodoo_regs.h"
#include "video.h"
#include "../system/memory.h"
#include "../system/scheduler.h"

void Voodoo::SetPeer(Voodoo* peer, int board)
{
    m_peer = peer;
    m_board = board;
    m_snooped = false;
    m_interleaved = false;
    m_paired = false;
    m_linked = false;
    m_restoring = false;
    m_pipeline_dirty = true;
    m_raster->SetInterleave(false, 0);
    m_raster->SetHelperAllowed(!IsValidPointer(peer), board);
    ScheduleRetrace();
}

void Voodoo::RestorePair()
{
    m_restoring = false;
    m_peer->m_restoring = false;
    UpdatePair(false);
}

void Voodoo::UpdatePair(bool synchronize)
{
    if (!IsValidPointer(m_peer) || m_restoring || m_peer->m_restoring)
        return;

    Voodoo* boards[2] = { this, m_peer };
    bool snooped = m_peer->IsSnooping();
    bool snooping = IsSnooping();
    bool interleaved[2];

    for (int i = 0; i < 2; i++)
        interleaved[i] = (boards[i]->m_state.regs[k_voodoo_fbi_init1] & k_voodoo2_init1_interleave) != 0;

    bool paired = interleaved[0] && interleaved[1] && (snooped != snooping) && (GetLineParity() != m_peer->GetLineParity());
    bool linked = paired && m_enabled && m_peer->m_enabled && m_video_timing.running && m_peer->m_video_timing.running;
    bool was_linked = m_linked;
    u64 clocks = m_scheduler->GetClocks();

    if (linked && !was_linked && synchronize)
    {
        Synchronize(clocks);
        m_peer->Synchronize(clocks);
    }

    m_snooped = snooped;
    m_peer->m_snooped = snooping;

    for (int i = 0; i < 2; i++)
    {
        Voodoo* board = boards[i];
        board->m_interleaved = interleaved[i];
        board->m_paired = paired;
        board->m_linked = linked;
        board->m_pipeline_dirty = true;
        board->m_raster->SetInterleave(interleaved[i], board->GetLineParity());
    }

    if (linked)
    {
        Voodoo* leader = IsPairLeader() ? this : m_peer;
        Voodoo* follower = leader->m_peer;
        follower->m_state.frame_start_clocks = leader->m_state.frame_start_clocks;
        follower->m_state.frame_fraction = leader->m_state.frame_fraction;
    }

    if (linked || was_linked)
    {
        for (int i = 0; i < 2; i++)
        {
            boards[i]->ScheduleRetrace();
            boards[i]->ScheduleInterrupts(clocks);
        }

        m_video->ScheduleEvent();
    }

    UpdateOutput();
}

void Voodoo::WritePair(u32 offset, u32 value, bool wide)
{
    GDOX_Bus_Access_Context* context = m_memory->GetAccessContext();
    bool valid = IsValidPointer(context);
    u32 start = valid ? context->wait_cycles : 0;
    u32 own = 0;

    for (int i = 0; i < 2; i++)
    {
        Voodoo* board = i == 0 ? this : m_peer;

        if (wide)
            board->AcceptWrite32(offset, value);
        else
            board->AcceptWrite16(offset, (u16)value);

        if (valid && (i == 0))
        {
            own = context->wait_cycles;
            context->wait_cycles = start;
        }
    }

    if (valid)
        context->wait_cycles = MAX(context->wait_cycles, own);
}

void Voodoo::WaitPair(u64 clocks)
{
    GDOX_Bus_Access_Context* context = m_memory->GetAccessContext();
    bool valid = IsValidPointer(context);
    u32 start = valid ? context->wait_cycles : 0;
    WaitIdle(clocks);
    u32 own = valid ? context->wait_cycles : 0;

    if (valid)
        context->wait_cycles = start;

    m_peer->WaitIdle(clocks);

    if (valid)
        context->wait_cycles = MAX(context->wait_cycles, own);
}

void Voodoo::SynchronizePair(u64 clocks)
{
    while (MIN(GetEventClocks(), m_peer->GetEventClocks()) <= clocks)
    {
        u64 event = MIN(GetEventClocks(), m_peer->GetEventClocks());
        RunPair(event);

        if (m_interrupt_clocks <= event)
            ScheduleInterrupts(event);
        else if (m_peer->m_interrupt_clocks <= event)
            m_peer->ScheduleInterrupts(event);
        else
            RetracePair(event);
    }

    RunPair(clocks);
}

void Voodoo::RunPair(u64 clocks)
{
    do
    {
        RunQueue(clocks);
        m_peer->RunQueue(clocks);
    }
    while (SwapPair(clocks));
}

bool Voodoo::SwapPair(u64 clocks)
{
    if (!IsSwapDue() || !m_peer->IsSwapDue() || m_extended.flip_pending || m_peer->m_extended.flip_pending)
        return false;

    u64 ready = MAX(m_state.busy_clocks, m_peer->m_state.busy_clocks);

    if ((ready > clocks) || (ready >= m_event_clocks) || !IsInRetrace(ready))
        return false;

    CompleteSwap(ready);
    m_peer->CompleteSwap(ready);
    return true;
}

void Voodoo::RetracePair(u64 clocks)
{
    Voodoo* boards[2] = { this, m_peer };
    m_state.frame_fraction = (u32)(m_video_timing.frame_fixed + m_state.frame_fraction);
    m_state.frame_start_clocks = clocks;
    m_peer->m_state.frame_fraction = m_state.frame_fraction;
    m_peer->m_state.frame_start_clocks = clocks;

    if (IsDisplayed())
        m_video->CompleteVoodooFrame(this);

    bool ready = true;

    for (int i = 0; i < 2; i++)
    {
        Voodoo_State& state = boards[i]->m_state;
        state.frame_count++;

        if (state.retrace_count < 0xFF)
            state.retrace_count++;

        ready = ready && (boards[i]->m_extended.flip_pending || boards[i]->IsSwapDue());
    }

    for (int i = 0; i < 2; i++)
    {
        if (ready)
            boards[i]->CompletePending(clocks);

        boards[i]->ScheduleRetrace();
        boards[i]->RaiseInterrupt(k_voodoo2_intr_vsync_start);
        boards[i]->ScheduleInterrupts(clocks);
    }
}

void Voodoo::CompletePending(u64 clocks)
{
    if (m_extended.flip_pending)
        CompleteFlip(clocks);
    else
        CompleteSwap(clocks);
}

bool Voodoo::CanReachSwap() const
{
    if (m_state.swap_waiting || m_extended.flip_pending)
        return true;

    if (m_extended.interrupt_waiting)
        return false;

    return (m_state.queue_count > 0) ||
        (IsCommandFifo() && (m_state.regs[k_voodoo_cmd_fifo_depth] > 0));
}

u64 Voodoo::GetWaitClocks(u64 clocks) const
{
    if (!m_state.swap_waiting)
        return m_state.busy_clocks;

    if (!m_linked)
        return m_event_clocks;

    u64 ready = MAX(m_state.busy_clocks, m_peer->m_state.busy_clocks);
    u64 retrace = IsPairLeader() ? m_event_clocks : m_peer->m_event_clocks;
    return ready > clocks ? MIN(ready, retrace) : retrace;
}

bool Voodoo::HasGuardLines() const
{
    u32 origin = (m_state.regs[k_voodoo_fbi_init3] >> 22) & 0x3FF;
    return m_paired && (m_video_timing.height > 2) && (origin == m_video_timing.height - 2);
}
