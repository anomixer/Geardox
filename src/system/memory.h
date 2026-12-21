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

#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>
#include <iostream>
#include "../common/common.h"
#include "../common/debug_memory.h"
#include "../i386/dynarec_platform.h"

static const u32 k_memory_state_page = 4096;
static const u8 k_memory_dirty_rewind = 0x01;
static const u8 k_memory_dirty_runahead = 0x02;

class StateSerializer;

typedef u8 (*GDOX_Memory_Read8_Fn)(void* device, u32 offset);
typedef u16 (*GDOX_Memory_Read16_Fn)(void* device, u32 offset);
typedef u32 (*GDOX_Memory_Read32_Fn)(void* device, u32 offset);
typedef void (*GDOX_Memory_Write8_Fn)(void* device, u32 offset, u8 value);
typedef void (*GDOX_Memory_Write16_Fn)(void* device, u32 offset, u16 value);
typedef void (*GDOX_Memory_Write32_Fn)(void* device, u32 offset, u32 value);
typedef void (*GDOX_Memory_Code_Write_Fn)(void* context, u32 offset, u32 size, bool changed);

class Memory
{
public:
    struct Memory_State
    {
        u8* main_ram;
    };

public:
    Memory();
    ~Memory();
    void Init();
    void Reset();

    u8 Read8Physical(u32 physical, GDOX_Bus_Access_Context& context);
    u8 Read8DMA(u32 address, GDOX_Bus_Access_Context& context);
    u16 Read16Physical(u32 physical, GDOX_Bus_Access_Context& context);
    u32 Read32Physical(u32 physical, GDOX_Bus_Access_Context& context);
    void Write8Physical(u32 physical, u8 value, GDOX_Bus_Access_Context& context);
    void Write8DMA(u32 address, u8 value, GDOX_Bus_Access_Context& context);
    void Write16Physical(u32 physical, u16 value, GDOX_Bus_Access_Context& context);
    void Write32Physical(u32 physical, u32 value, GDOX_Bus_Access_Context& context);

    void ClearDebugRegions();
    bool RegisterDebugRegion(int id, const char* name, const u8* read_data, u8* write_data, u32 size, u32 physical_base, u32 flags);
    bool RegisterHandlerRegion(int id, const char* name, u32 size, u32 physical_base, u32 flags, void* device,
        GDOX_Memory_Read8_Fn read8, GDOX_Memory_Write8_Fn write8, GDOX_Memory_Read8_Fn peek8);
    bool SetRegionWideHandlers(int id, GDOX_Memory_Write16_Fn write16, GDOX_Memory_Write32_Fn write32);
    bool SetRegionWideReadHandlers(int id, GDOX_Memory_Read16_Fn read16, GDOX_Memory_Read32_Fn read32);
    bool SetRegionMapped(int id, bool mapped);
    bool SetRegionSpan(int id, u32 physical_base, u32 size, const u8* read_data, u8* write_data);
    bool SetRegionData(int id, const u8* read_data, u8* write_data);
    bool SetRegionHandlerRange(int id, u32 offset, u32 size, bool reads);
    bool SetRegionPages(int id, u64 pages);
    bool SetRegionOverlay(int id, bool overlay);
    int GetDebugRegionCount() const;
    bool GetDebugRegion(int index, GDOX_Debug_Memory_Region& region) const;
    void DebugReadRegionBlock(int id, u32 offset, u8* data, GDOX_Debug_Memory_Status* status, u32 size) const;
    bool DebugWriteRegionBlock(int id, u32 offset, const u8* data, u32 size);

    bool TryPeekPhysical(u32 physical, u8& value) const;
    const u8* GetPhysicalReadSpan(u32 physical, u32 size) const;
    bool TryPeekPhysicalBlock(u32 physical, u8* data, u32 size) const;
    void DebugReadPhysicalBlock(u32 physical, u8* data, GDOX_Debug_Memory_Status* status, u32 size) const;
    void DebugReadBusBlock(u32 bus_address, u8* data, GDOX_Debug_Memory_Status* status, u32 size) const;
    bool DebugCanWritePhysicalBlock(u32 physical, u32 size) const;
    bool DebugWritePhysicalBlock(u32 physical, const u8* data, u32 size);
    bool DebugWriteBusBlock(u32 bus_address, const u8* data, u32 size);
    bool DebugTranslatePhysical(u32 physical, GDOX_Debug_Memory_Translation& translation) const;
    bool DebugTranslateBus(u32 bus_address, GDOX_Debug_Memory_Translation& translation) const;

    void PrepareCPUMap();
    const u8* const* GetCPUReadPages() const;
    u8* const* GetCPUWritePages() const;
    const u8* GetCPUPageBus() const;

    void SetPhysicalAddressMask(u32 mask);
    void SetA20(bool enabled);
    bool IsA20Enabled() const;
    u32 GetMapGeneration() const;
    GDOX_Bus_Access_Context* GetAccessContext() const;
    u32 GetRegionGeneration() const;
    u32 GetRAMGeneration() const;
#if !defined(GDOX_DISABLE_DYNAREC)
    void SetCodeWriteCallback(void* context, GDOX_Memory_Code_Write_Fn callback);
    void SetCodePage(u32 page, bool code);
    bool IsReadOnlyHost(const u8* host) const;
#endif
    u64 GetDebugSnapshotId() const;
    void InvalidateDebugSnapshot();
    void SetDirtyTracking(u8 consumer, bool enabled);
    void SetHostVideoPages(bool host);
    bool IsDirtyMapValid(u8 consumer) const;
    const u8* GetDirtyPages() const;
    u32 GetDirtyPageCount() const;
    void ClearDirtyPages(u8 consumer);
    void SetStateRAM(bool included);

    u8* GetWorkingRAM();
    size_t GetWorkingRAMSize() const;
    u8* GetMainRAM();
    u32 GetMainRAMSize() const;
    void SetMainRAMSize(u32 size);
    u8* GetVideoRAM();
    size_t GetVideoRAMSize() const;
    Memory_State* GetState();
    void SaveState(std::ostream& stream, bool sparse = false);
    void LoadState(std::istream& stream, int version = GDOX_SAVESTATE_VERSION);

private:
    struct DebugRegion
    {
        GDOX_Debug_Memory_Region info;
        const u8* read_data;
        u8* write_data;
        void* device;
        GDOX_Memory_Read8_Fn read8;
        GDOX_Memory_Write8_Fn write8;
        GDOX_Memory_Read8_Fn peek8;
        GDOX_Memory_Read16_Fn read16;
        GDOX_Memory_Read32_Fn read32;
        GDOX_Memory_Write16_Fn write16;
        GDOX_Memory_Write32_Fn write32;
        u32 handler_offset;
        u32 handler_size;
        bool handler_reads;
        u64 pages;
    };

    const DebugRegion* FindRegion(int id) const;
    DebugRegion* FindRegion(int id);
    const DebugRegion* FindMappedRegion(u32 bus_address) const;
    DebugRegion* FindMappedRegion(u32 bus_address);
    const DebugRegion* FindMappedSpan(u32 physical, u32 size) const;
    static u64 GetSpanPages(const DebugRegion& region, u64 start, u64 end);
    static bool HoldsPage(const DebugRegion& region, u64 address);
    const DebugRegion* FindPageSpan(u32 physical, u32 size) const;
    const u8* FindReadSpan(u32 physical, u32 size, const DebugRegion*& region) const;
    bool IsHandlerSpan(const DebugRegion* region, u32 offset, u32 size) const;
    GDOX_Debug_Memory_Status DebugReadRegion(int id, u32 offset, u8& value) const;
    GDOX_Debug_Memory_Status DebugReadBus(u32 bus_address, u8& value) const;
    GDOX_Debug_Memory_Status ReadRegion(const DebugRegion& region, u32 offset, u8& value) const;
    u8 ReadBus(u32 bus_address, GDOX_Bus_Access_Context& context);
    u8 ReadRegionBus(const DebugRegion& region, u32 offset, GDOX_Bus_Access_Context& context);
    void WriteBus(u32 bus_address, u8 value, GDOX_Bus_Access_Context& context);
    void WriteRegionBus(const DebugRegion* region, u32 bus_address, u8 value, GDOX_Bus_Access_Context& context);
    void SynchronizeRegister(GDOX_Bus_Access_Context& context);
    u32 NormalizePhysicalAddress(u32 physical) const;
    static u8 GetBusClass(const GDOX_Debug_Memory_Region& info);
    bool IsCanonicalPage(u32 page) const;
    bool IsCPUPage(u32 page) const;
    void ApplyAddressMask();
    void RemapA20Pages();
    void UpdateRAMRegions();
    void UpdateCPUPage(u32 page);
    void UpdateCPUPage(u32 page, const DebugRegion* region);
    void RemapRange(u32 base, u32 size);
    void UpdateRAMPage(u32 page);
    bool AllowsWritePointer(u32 page, const u8* host) const;
    void MarkDirty(const DebugRegion* region, u32 offset, u32 size);
#if !defined(GDOX_DISABLE_DYNAREC)
    void NotifyCodeWrite(const DebugRegion* region, u32 offset, u32 size, bool changed);
#endif
    void Serialize(StateSerializer& serializer, int version, bool sparse);
    void SanitizeState();

private:
    const u8** m_cpu_read_pages;
    u8** m_cpu_write_pages;
    u8* m_cpu_page_regions;
    u8* m_cpu_page_bus;
    u32 m_cpu_map_generation;

    DebugRegion m_debug_regions[GDOX_DEBUG_MEMORY_MAX_REGIONS];
    int m_debug_region_count;
    u32 m_physical_address_mask;
    u32 m_map_address_mask;
    bool m_a20_enabled;
    u32 m_map_generation;
    u32 m_region_generation;
    u32 m_ram_generation;
    u64 m_debug_snapshot_id;

    u8* m_working_ram;
    size_t m_working_ram_size;
    u32 m_working_ram_base;
    u8* m_dirty_pages;
    u32 m_dirty_page_count;
    u8 m_dirty_tracking;
    bool m_host_video_pages;
    u8 m_dirty_valid;
    bool m_state_ram;
    u32 m_main_ram_size;
    Memory_State m_state;

    u8* m_video_ram;
    size_t m_video_ram_size;
    GDOX_Bus_Access_Context* m_access_context;

#if !defined(GDOX_DISABLE_DYNAREC)
    u8* m_code_pages;
    u32 m_code_page_count;
    void* m_code_write_context;
    GDOX_Memory_Code_Write_Fn m_code_write_callback;
#endif
};

#include "memory_inline.h"

#endif /* MEMORY_H */
