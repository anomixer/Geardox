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

#ifndef VOODOO_H
#define VOODOO_H

#include <iostream>
#include "../common/common.h"
#include "voodoo_regs.h"
#include "voodoo_raster.h"

#define VOODOO_FB_SIZE 0x200000
#define VOODOO_FB_PIXELS (VOODOO_FB_SIZE / 2)
#define VOODOO2_FB_SIZE 0x400000
#define VOODOO2_FB_PIXELS (VOODOO2_FB_SIZE / 2)
#define VOODOO2_FB_PAGES (VOODOO2_FB_SIZE >> 12)
#define VOODOO2_VERTEX_VALUES 14
#define VOODOO2_PACKET_VALUES 16
#define VOODOO_PCI_FIFO_SIZE 64
#define VOODOO_QUEUE_SIZE (VOODOO_PCI_FIFO_SIZE + 0x10000)
#define VOODOO_CLUT_SIZE 33
#define VOODOO_COUNTERS 5

class Memory;
class PIC;
class Scheduler;
class StateSerializer;
class TraceLogger;
class Video;
class VoodooDac;
class VoodooTrex;

class Voodoo
{
public:
    struct Voodoo_Entry
    {
        u32 address;
        u32 data;
    };

    struct Voodoo_Params
    {
        s32 vertex[6];
        u32 start[5];
        u32 dx[5];
        u32 dy[5];
        s64 start_w;
        s64 dwdx;
        s64 dwdy;
    };

    struct Voodoo_State
    {
        u32 regs[VOODOO_REGISTERS];
        Voodoo_Params params;
        u32 init_enable;
        u32 pci_base;
        u8 pci_command;
        u8 pci_line;
        u8 dac_read;
        u8 swaps_pending;
        bool swap_waiting;
        u8 front_buffer;
        u8 back_buffer;
        u8 retrace_count;
        u32 swap_command;
        u32 queue_read;
        u32 queue_count;
        u64 busy_clocks;
        u32 busy_fraction;
        u64 frame_start_clocks;
        u32 frame_fraction;
        u32 frame_count;
        u32 counters[VOODOO_COUNTERS];
        u32 clut[VOODOO_CLUT_SIZE];
    };

    struct Voodoo_Packet
    {
        u32 type;
        u32 remaining;
        u32 address;
        u32 mask;
        u32 command;
        u32 padding;
        u32 vertices;
        u32 step;
        u32 first_mask;
        u32 last_mask;
    };

    struct Voodoo_Extended
    {
        u32 config_scratch;
        u32 silicon_process;
        u64 silicon_clocks;
        u32 swap_history;
        u32 triangles_out;
        bool flip_pending;
        bool interrupt_waiting;
        bool interrupt_active;
        u32 fifo_return;
        u32 fifo_words;
        bool fifo_starved;
        Voodoo_Packet packet;
        float vertex[VOODOO2_VERTEX_VALUES];
        float vertices[3][VOODOO2_VERTEX_VALUES];
        u32 setup_count;
        bool setup_parity;
        s32 blit_x;
        s32 blit_y;
        bool blit_active;
    };

    struct Voodoo_Video
    {
        bool running;
        u32 clock;
        u32 h_total;
        u32 v_total;
        u32 v_sync;
        u32 width;
        u32 height;
        u64 line_fixed;
        u64 frame_fixed;
    };

public:
    Voodoo(int model);
    ~Voodoo();
    void Init(Video* video, Scheduler* scheduler, Memory* memory, PIC* pic);
    int GetModel() const;
    void SetTraceLogger(TraceLogger* trace_logger);
    void SetEnabled(bool enabled);
    bool IsEnabled() const;
    void SetThreaded(bool threaded);
    bool IsThreaded() const;
    void SyncRender() const;
    void SetPeer(Voodoo* peer, int board);
    void RestorePair();
    bool IsPaired() const;
    bool IsPairLeader() const;
    void Reset();
    void Synchronize(u64 clocks);
    void HandleEvent(u64 clocks);
    u64 GetEventClocks() const;
    void Drain();
    bool IsDisplayed() const;
    void RenderFrame(u32* destination);
    int GetFrameWidth() const;
    int GetFrameHeight() const;
    float GetFrameTime() const;
    const Voodoo_Video* GetVideo() const;
    void UpdateWindow();
    u16* GetFrameBuffer();
    VoodooDac* GetDac();
    VoodooTrex* GetTrex(int unit = 0);
    int GetTrexCount() const;
    u32 GetFrameBufferSize() const;
    u32 GetAuxBase() const;
    int GetAuxBuffer() const;
    u32 GetBufferBase(int buffer) const;
    u32 GetRowPixels() const;
    u32 GetQueueCount() const;
    u64 GetBusyClocks() const;
    u32 GetStatus(u64 clocks) const;
    u32 GetBufferRows() const;
    u32 GetFbiClock() const;
    void RenderBuffer(int buffer, u32* destination, u32 width, u32 height) const;
    void SetDirtyTracking(bool enabled);
    const u8* GetDirtyPages() const;
    void ClearDirtyPages();
    Voodoo_State* GetState();
    Voodoo_Extended* GetExtended();
    bool IsCommandFifo() const;
    void SaveState(std::ostream& stream);
    void LoadState(std::istream& stream);

    static u8 ReadConfigCallback(void* device, u8 function, u8 offset);
    static void WriteConfigCallback(void* device, u8 function, u8 offset, u8 value);
    static u8 ReadCallback(void* device, u32 offset);
    static u8 PeekCallback(void* device, u32 offset);
    static void WriteCallback(void* device, u32 offset, u8 value);
    static u16 Read16Callback(void* device, u32 offset);
    static u32 Read32Callback(void* device, u32 offset);
    static void Write16Callback(void* device, u32 offset, u16 value);
    static void Write32Callback(void* device, u32 offset, u32 value);
    u8 ReadConfig(u8 function, u8 offset);
    void WriteConfig(u8 function, u8 offset, u8 value);
    u32 Read32(u32 offset);
    u32 Peek32(u32 offset) const;
    void Write32(u32 offset, u32 value);
    void Write16(u32 offset, u16 value);

private:
    u64 GetAccessClocks();
    void AcceptWrite32(u32 offset, u32 value);
    void AcceptWrite16(u32 offset, u16 value);
    void WritePair(u32 offset, u32 value, bool wide);
    void WaitPair(u64 clocks);
    bool IsSnooping() const;
    u32 GetLineParity() const;
    const Voodoo_Video& GetBeam() const;
    void UpdatePair(bool synchronize);
    void SynchronizePair(u64 clocks);
    void RunPair(u64 clocks);
    bool SwapPair(u64 clocks);
    void RetracePair(u64 clocks);
    bool IsSwapDue() const;
    void CompletePending(u64 clocks);
    bool CanReachSwap() const;
    u64 GetWaitClocks(u64 clocks) const;
    s64 CountBoardPixels(int count) const;
    bool HasGuardLines() const;
    void Push(u32 address, u32 data, u64 clocks);
    void RunQueue(u64 clocks);
    void RunEntry(u32 address, u32 data);
    void AddBusy(u32 fbi_clocks);
    u32 GetQueueCapacity() const;
    u32 ReadRegister(u32 offset, u64 clocks);
    u32 PeekRegister(int reg) const;
    void WriteRegister(u32 offset, u32 value, u64 clocks);
    void WriteInit(int reg, u32 value, u64 clocks);
    void WriteFifoRegister(u32 address, u32 value);
    void WriteChipRegister(u32 chip, int reg, u32 value);
    void WriteTexture(u32 offset, u32 data, u32 disabled = 0);
    bool IsStalled() const;
    void WaitIdle(u64 clocks, u32 limit = 0);
    bool IsTriple() const;
    void StartFlip();
    void CompleteFlip(u64 clocks);
    void CompleteSwap(u64 clocks);
    void WriteExtendedInit(int reg, u32 value, u64 clocks);
    bool IsImmediateRegister(int reg) const;
    u32 ReadSiliconProcess() const;
    void SerializeExtended(StateSerializer& serializer);
    void SanitizeExtended();
    void WriteFbiRegister(int reg, u32 value);
    void Triangle(u32 sign);
    void CorrectSubpixel();
    void DrawTriangle(u32 sign, bool subpixel);
    void WriteSetupRegister(int reg, u32 value);
    void SetupVertex(bool begin);
    void SetupTriangle(const float* a, const float* b, const float* c);
    void WriteBlitRegister(int reg, u32 value);
    void StartBlit();
    void FillPages(u32 page, u32 count, u32 column, u32 columns, u16 color);
    void FillRectangle();
    void CopyRectangle();
    void WriteBlitData(u32 value);
    void WriteBlitPixel(s32 x, s32 y, u16 source);
    u32 GetBlitAddress(u32 base, u32 stride, bool tiled, s32 x, s32 y) const;
    void WriteCommandFifo(u32 offset, u32 value);
    void PublishFifo(u32 address);
    void ServiceFifo();
    void RunFifo(u64 clocks);
    void UpdateFifoCheck(u64 clocks);
    u32 GetPacketWords() const;
    void RunCommand(u32 word);
    void RunHeader(u32 word);
    void RunVertexWord(u32 word);
    void BuildPacketValues();
    void SetVertexColor(u32 color, bool rgb, bool alpha);
    void ResetFifo();
    void WriteUserInterrupt(u32 value);
    void WriteInterruptControl(u32 value, u64 clocks);
    void RaiseInterrupt(u32 flag);
    void UpdateInterrupt();
    void ScheduleInterrupts(u64 clocks);
    void AddSwapHistory();
    u32 GetHVRetrace(u64 clocks) const;
    void FastFill();
    void Swap(u32 value);
    void ApplySwap();
    void ResumeQueue(u64 clocks);
    void Retrace(u64 clocks);
    u32 ReadLFB(u32 offset);
    u32 ReadPixels(s32 x, s32 y);
    void WriteLFB(u32 offset, u32 value, u32 mask);
    void WriteClut(u32 value);
    void WriteDac(u32 value);
    void UpdatePipeline();
    void UpdateVideo(u64 clocks);
    void UpdateOutput();
    void UpdateClutColors();
    void UpdateFbiClock();
    void ScheduleRetrace();
    u32 GetLine(u64 clocks) const;
    bool IsInRetrace(u64 clocks) const;
    u32 GetVRetrace(u64 clocks) const;
    void ResetGraphics();
    void UpdateThread();
    void TraceEvent(u8 event, u8 command, u32 value, u32 data, u32 pixels, u8 buffer);
    void Serialize(StateSerializer& serializer);
    void SanitizeState();

private:
    Voodoo_State m_state;
    Voodoo_Extended m_extended;
    Voodoo_Video m_video_timing;
    VoodooRaster::VoodooRaster_Pipeline m_pipeline;
    Video* m_video;
    Scheduler* m_scheduler;
    Memory* m_memory;
    PIC* m_pic;
    TraceLogger* m_trace_logger;
    Voodoo* m_peer;
    int m_board;
    bool m_snooped;
    bool m_interleaved;
    bool m_paired;
    bool m_linked;
    bool m_restoring;
    u8 m_flipped_buffers;
    VoodooDac* m_dac;
    VoodooTrex* m_trex[VOODOO2_TREX_UNITS];
    VoodooRaster* m_raster;
    int m_model;
    u16* m_frame_buffer;
    u32 m_frame_buffer_pixels;
    u8* m_texture_memory;
    bool m_enabled;
    bool m_dual_texture;
    bool m_thread_requested;
    bool m_pipeline_dirty;
    u64 m_event_clocks;
    u64 m_fbi_ratio;
    u32 m_fbi_clock;
    u8 m_reg_flags[VOODOO_REGISTERS];
    u8 m_alt_map[VOODOO_REGISTERS];
    u32 m_clut_colors[65536];
    bool m_dirty_tracking;
    u8 m_dirty_pages[VOODOO2_FB_PAGES];
    u8 m_texture_pages[VOODOO2_TEXTURE_PAGES];
    u32 m_fifo_check;
    u8 m_packet_values[VOODOO2_PACKET_VALUES];
    u32 m_packet_value_count;
    u64 m_interrupt_clocks;
    int m_interrupt_line;
    VoodooRaster::VoodooRaster_Span m_spans[VOODOO_RASTER_MAX_SPANS];
    Voodoo_Entry m_queue[VOODOO_QUEUE_SIZE];
};

static const u32 k_voodoo_window_size = 0x1000000;
static const u32 k_voodoo_lfb_base = 0x400000;
static const u32 k_voodoo_texture_base = 0x800000;
static const u32 k_voodoo_base_mask = 0xFF000000;
static const u32 k_voodoo_init3_straps = 0x00001F00;
static const u32 k_voodoo_init3_strap_values = 0x00000200;
static const u32 k_voodoo_triangle_setup = 16;
static const u32 k_voodoo_triangle_floor_subpixel = 40;
static const u32 k_voodoo_triangle_floor_texture = 60;
static const u32 k_voodoo_pixel_rate = 297;
static const u32 k_voodoo_pixel_rate_rmw = 340;
static const u32 k_voodoo_fastfill_line = 39;
static const u32 k_voodoo2_triangle_floor = 30;
static const u32 k_voodoo2_base_flags = 0x08;
static const u32 k_voodoo2_fifo_base = 0x200000;
static const u32 k_voodoo2_queue_command = 0x80000000;
static const u32 k_voodoo_packet_none = 0xFFFFFFFF;
static const u32 k_voodoo2_fifo_batch = 64;

#include "voodoo_inline.h"

#endif /* VOODOO_H */
