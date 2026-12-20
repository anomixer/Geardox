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

#include <algorithm>
#include <chrono>
#include <deque>
#include <new>
#include "floppy_disk.h"
#include "floppy_image.h"
#include "../media/crc.h"
#include "../common/state_serializer.h"

struct FloppyDisk_Change
{
    u64 before;
    u64 after;
    u32 offset;
    bool format;
    std::vector<u8> data;
    std::vector<FloppyImage_Weak> weak;
};

struct FloppyDisk_Journal
{
    u64 generation;
    u64 position;
    u64 next;
    size_t cursor;
    size_t bytes;
    std::deque<FloppyDisk_Change> changes;
};

FloppyDisk::FloppyDisk()
{
    InitPointer(m_journal);
    m_recorded_page = 0xFFFFFFFF;
    InitPointer(m_image);
    InitPointer(m_weak);
    m_write_count = 0;
    m_weak_count = 0;
    memset(&m_state, 0, sizeof(m_state));
    m_state.rpm = 300;
}

FloppyDisk::~FloppyDisk()
{
    SafeDelete(m_journal);
    SafeDeleteArray(m_image);
    SafeDeleteArray(m_weak);
}

bool FloppyDisk::Insert(const u8* data, u32 size, bool write_protected, u32 base_crc, u32 data_crc, const u8* source,
    u32 source_size)
{
    u32 image_size = 0;
    u8* image = FloppyImage::Load(data, size, &image_size);

    if (!IsValidPointer(image))
        return false;

    SafeDelete(m_journal);
    SafeDeleteArray(m_image);
    m_image = image;
    m_state.inserted = true;
    m_state.write_protected = write_protected || (image[0x1A] & 0x10) != 0;
    m_state.dirty = false;
    m_state.base_crc = base_crc != 0 ? base_crc : CalculateCRC32(0, data, size);
    m_state.size = image_size;
    m_state.data_crc = data_crc != 0 ? data_crc : FloppyImage::GetDataCRC(image, image_size);
    ClearWeakBytes();

    // A working copy takes its weak bytes from the source image it was made from
    if (IsValidPointer(source))
        m_weak = FloppyImage::GetWeakBytes(source, source_size, image, image_size, &m_weak_count);
    else
        m_weak = FloppyImage::GetWeakBytes(data, size, image, image_size, &m_weak_count);

    Identify();
    return true;
}

void FloppyDisk::Eject()
{
    SafeDelete(m_journal);
    SafeDeleteArray(m_image);
    ClearWeakBytes();
    memset(&m_state, 0, sizeof(m_state));
    m_state.rpm = 300;
}

void FloppyDisk::Swap(FloppyDisk& other)
{
    std::swap(m_journal, other.m_journal);
    std::swap(m_recorded_page, other.m_recorded_page);
    FloppyDisk_State state = m_state;
    u8* image = m_image;
    u32 write_count = m_write_count;
    FloppyImage_Weak* weak = m_weak;
    u32 weak_count = m_weak_count;
    m_state = other.m_state;
    m_image = other.m_image;
    m_write_count = other.m_write_count;
    m_weak = other.m_weak;
    m_weak_count = other.m_weak_count;
    other.m_state = state;
    other.m_image = image;
    other.m_write_count = write_count;
    other.m_weak = weak;
    other.m_weak_count = weak_count;
}

u8 FloppyDisk::ReadWeakByte(u32 offset, u8 fill) const
{
    u32 index = FindWeakByte(offset);
    return index < m_weak_count && m_weak[index].offset == offset ? m_weak[index].value : ReadByte(offset, fill);
}

u32 FloppyDisk::FindWeakByte(u32 offset) const
{
    u32 low = 0;
    u32 high = m_weak_count;

    while (low < high)
    {
        u32 middle = (low + high) / 2;

        if (m_weak[middle].offset < offset)
            low = middle + 1;
        else
            high = middle;
    }

    return low;
}

void FloppyDisk::RemoveWeakByte(u32 offset)
{
    u32 index = FindWeakByte(offset);

    if (index >= m_weak_count || m_weak[index].offset != offset)
        return;

    memmove(m_weak + index, m_weak + index + 1, (m_weak_count - index - 1) * sizeof(FloppyImage_Weak));
    m_weak_count--;
}

void FloppyDisk::ClearWeakBytes()
{
    SafeDeleteArray(m_weak);
    m_weak_count = 0;
}

int FloppyDisk::GetSectors(int track, FloppyDisk_Sector* sectors) const
{
    if (!m_state.inserted || track < 0 || track >= k_floppy_tracks)
        return 0;

    u32 offset = read_u32_le(m_image + 0x20 + track * 4);

    if (offset == 0)
        return 0;

    int count = MIN((int)read_u16_le(m_image + offset + 4), k_floppy_max_sectors);

    for (int i = 0; i < count; i++)
    {
        const u8* header = m_image + offset;
        FloppyDisk_Sector& sector = sectors[i];
        sector.header = offset;
        memcpy(sector.id, header, 4);
        sector.size = read_u16_le(header + 14);
        sector.fm = (header[6] & k_floppy_density_fm) != 0;
        sector.deleted = (header[7] & k_floppy_deleted) != 0;
        sector.status = header[8];
        offset += k_floppy_sector_header_size + sector.size;
    }

    return count;
}

void FloppyDisk::SetSectorStatus(u32 header, bool deleted, u8 status)
{
    if ((header > m_state.size) || (m_state.size - header < k_floppy_sector_header_size))
        return;

    if (IsValidPointer(m_journal))
    {
        RecordChange(header + 7, false);
        RecordChange(header + 8, false);
    }

    m_image[header + 7] = deleted ? k_floppy_deleted : 0x00;
    m_image[header + 8] = status;
    m_state.dirty = true;
    m_write_count++;
}

bool FloppyDisk::ReplaceTrack(int track, const u8* sectors, u32 size, u32 rpm)
{
    FloppyDisk_Sector old[k_floppy_max_sectors];
    int count = GetSectors(track, old);
    u32 start = count > 0 ? old[0].header : m_state.size;
    u32 end = count > 0 ? old[count - 1].header + k_floppy_sector_header_size + old[count - 1].size : m_state.size;

    for (int next = track + 1; count == 0 && next < k_floppy_tracks && start == m_state.size; next++)
    {
        u32 offset = read_u32_le(m_image + 0x20 + next * 4);

        if (offset != 0)
            start = end = offset;
    }

    u32 image_size = 0;
    u8* image = FloppyImage::ReplaceTrack(m_image, m_state.size, track, sectors, size, &image_size);

    if (!IsValidPointer(image))
        return false;

    if (IsValidPointer(m_journal))
        RecordChange(0, true);

    SafeDeleteArray(m_image);
    m_image = image;
    m_state.size = image_size;
    m_state.dirty = true;
    m_write_count++;

    // The new track loses its weak bytes and the runs after it move by the change in its size
    u32 kept = 0;

    for (u32 i = 0; i < m_weak_count; i++)
    {
        if (m_weak[i].offset >= start && m_weak[i].offset < end)
            continue;

        m_weak[kept].offset = m_weak[i].offset >= end ? m_weak[i].offset - (end - start) + size : m_weak[i].offset;
        m_weak[kept].value = m_weak[i].value;
        kept++;
    }

    m_weak_count = kept;

    if (m_state.media == FLOPPY_MEDIA_2HD || m_state.media == FLOPPY_MEDIA_ED)
    {
        FloppyDisk_Sector formatted[k_floppy_max_sectors];
        int formatted_count = GetSectors(track, formatted);

        m_state.media = GetTrackCells(formatted, formatted_count) > k_floppy_cells_2hd_300 ? FLOPPY_MEDIA_ED : FLOPPY_MEDIA_2HD;
        m_state.rpm = (u16)rpm;
    }

    return true;
}

bool FloppyDisk::ImportRaw(const u8* raw, u32 size)
{
    std::vector<u32> sectors;
    u32 sector_size = 0;

    if (!m_state.inserted || !FloppyImage::GetRawSectors(m_image, m_state.size, &sectors, &sector_size) ||
        (sectors.size() * sector_size != size))
        return false;

    for (size_t i = 0; i < sectors.size(); i++)
    {
        const u8* data = raw + (i * sector_size);

        if (memcmp(m_image + sectors[i], data, sector_size) == 0)
            continue;

        for (u32 j = 0; j < sector_size; j++)
            WriteByte(sectors[i] + j, data[j]);

        SetSectorStatus(sectors[i] - k_floppy_sector_header_size, false, 0x00);
    }

    return true;
}

u32 FloppyDisk::GetTrackCells(const FloppyDisk_Sector* sectors, int count) const
{
    u32 cells = 146;

    for (int i = 0; i < count; i++)
    {
        cells += 62 + (128U << (sectors[i].id[3] & 3));
    }

    return cells;
}

void FloppyDisk::Identify()
{
    u32 largest = 0;
    int formatted = 0;
    int overflowing = 0;
    int last_track = -1;
    FloppyDisk_Sector sectors[k_floppy_max_sectors];

    for (int track = 0; track < k_floppy_tracks; track++)
    {
        int count = GetSectors(track, sectors);
        u32 cells = GetTrackCells(sectors, count);

        if (count > 0)
        {
            last_track = track;
            formatted++;

            if (cells > k_floppy_cells_2hd_360)
                overflowing++;
        }

        largest = MAX(largest, cells);
    }

    u8 media = m_image[0x1B];

    if (largest > k_floppy_cells_2hd_300)
    {
        m_state.media = FLOPPY_MEDIA_ED;
        m_state.rpm = 300;
    }
    else if (largest > k_floppy_cells_2dd || media == k_floppy_media_2hd)
    {
        m_state.media = FLOPPY_MEDIA_2HD;
        m_state.rpm = (formatted == 0 || overflowing * 2 > formatted) ? 300 : 360;
    }
    else
    {
        bool narrow = last_track < 0 ? media == k_floppy_media_2d : (media == k_floppy_media_2d && last_track < 84);
        m_state.media = narrow ? FLOPPY_MEDIA_2D : FLOPPY_MEDIA_2DD;
        m_state.rpm = 300;
    }
}

void FloppyDisk::SaveState(std::ostream& stream, bool media)
{
    StateSerializer serializer(stream);
    Serialize(serializer, media, GDOX_SAVESTATE_VERSION);
}

void FloppyDisk::LoadState(std::istream& stream, int version)
{
    StateSerializer serializer(stream);
    bool media = false;
    Serialize(serializer, media, version);

    if (media)
        SanitizeState();
}

static size_t change_size(const FloppyDisk_Change& change)
{
    return sizeof(change) + change.data.size() + change.weak.size() * sizeof(FloppyImage_Weak);
}

void FloppyDisk::RecordChange(u32 offset, bool format)
{
    if (!format && ((offset >> 9) == m_recorded_page))
        return;

    FloppyDisk_Journal& journal = *m_journal;

    while (journal.changes.size() > journal.cursor)
    {
        journal.bytes -= change_size(journal.changes.back());
        journal.changes.pop_back();
    }

    while (journal.bytes > 16 * 1024 * 1024)
    {
        journal.bytes -= change_size(journal.changes.front());
        journal.changes.pop_front();
        journal.cursor--;
    }

    journal.changes.emplace_back();
    FloppyDisk_Change& change = journal.changes.back();
    change.before = journal.position;
    change.after = ++journal.next;
    change.format = format;
    change.offset = offset & ~511U;
    u32 size = format ? m_state.size : MIN(512U, m_state.size - change.offset);
    change.data.assign(m_image + change.offset, m_image + change.offset + size);

    if (m_weak_count != 0)
        change.weak.assign(m_weak, m_weak + m_weak_count);

    journal.bytes += change_size(change);
    journal.position = change.after;
    journal.cursor++;
    m_recorded_page = format ? 0xFFFFFFFF : offset >> 9;
}

void FloppyDisk::SwapChange(FloppyDisk_Change& change)
{
    m_journal->bytes -= change_size(change);

    if (change.format)
    {
        std::vector<u8> current(m_image, m_image + m_state.size);
        SafeDeleteArray(m_image);
        m_state.size = (u32)change.data.size();
        m_image = new u8[m_state.size];
        memcpy(m_image, change.data.data(), m_state.size);
        change.data.swap(current);
    }
    else
        std::swap_ranges(change.data.begin(), change.data.end(), m_image + change.offset);

    if (m_weak_count || !change.weak.empty())
    {
        std::vector<FloppyImage_Weak> current;

        if (m_weak_count)
            current.assign(m_weak, m_weak + m_weak_count);

        ClearWeakBytes();
        m_weak_count = (u32)change.weak.size();

        if (m_weak_count)
        {
            m_weak = new FloppyImage_Weak[m_weak_count];
            memcpy(m_weak, change.weak.data(), m_weak_count * sizeof(FloppyImage_Weak));
        }

        change.weak.swap(current);
    }

    m_journal->bytes += change_size(change);
}

bool FloppyDisk::RestoreChanges(u64 position)
{
    FloppyDisk_Journal& journal = *m_journal;
    size_t target = journal.cursor;
    u64 current = journal.position;

    while ((current > position) && (target > 0))
        current = journal.changes[--target].before;

    while ((current < position) && (target < journal.changes.size()))
        current = journal.changes[target++].after;

    if (current != position)
        return false;

    while (journal.cursor > target)
        SwapChange(journal.changes[--journal.cursor]);

    while (journal.cursor < target)
        SwapChange(journal.changes[journal.cursor++]);

    journal.position = position;
    return true;
}

void FloppyDisk::SerializeChanges(StateSerializer& serializer)
{
    if (serializer.IsSaving() && m_state.inserted && !IsValidPointer(m_journal))
    {
        m_journal = new FloppyDisk_Journal();
        m_journal->generation = (u64)std::chrono::steady_clock::now().time_since_epoch().count();
    }

    m_recorded_page = 0xFFFFFFFF;
    u64 generation = IsValidPointer(m_journal) ? m_journal->generation : 0;
    u64 position = IsValidPointer(m_journal) ? m_journal->position : 0;
    u32 writes = m_write_count;
    bool dirty = m_state.dirty;
    u8 media = m_state.media;
    u16 rpm = m_state.rpm;
    G_SERIALIZE(serializer, generation);
    G_SERIALIZE(serializer, position);
    G_SERIALIZE(serializer, writes);
    G_SERIALIZE(serializer, dirty);
    G_SERIALIZE(serializer, media);
    G_SERIALIZE(serializer, rpm);

    if (serializer.IsLoading() && IsValidPointer(m_journal) && (generation == m_journal->generation))
    {
        bool already_saved = !m_state.dirty && (position == m_journal->position);

        if (!RestoreChanges(position))
        {
            serializer.GetInputStream()->setstate(std::ios::failbit);
            return;
        }

        m_write_count = writes;
        m_state.dirty = dirty && !already_saved;
        m_state.media = media;
        m_state.rpm = rpm;
    }
}

void FloppyDisk::Serialize(StateSerializer& serializer, bool& media, int version)
{
    UNUSED(version);
    G_SERIALIZE(serializer, media);

    if (!media)
    {
        SerializeChanges(serializer);
        return;
    }

    if (serializer.IsLoading())
        SafeDelete(m_journal);

    G_SERIALIZE(serializer, m_state.inserted);
    G_SERIALIZE(serializer, m_state.write_protected);
    G_SERIALIZE(serializer, m_state.dirty);
    G_SERIALIZE(serializer, m_state.media);
    G_SERIALIZE(serializer, m_state.rpm);
    G_SERIALIZE(serializer, m_state.base_crc);
    G_SERIALIZE(serializer, m_state.size);

    if (serializer.IsLoading())
    {
        SafeDeleteArray(m_image);
        m_state.size = MIN(m_state.size, k_floppy_max_image_size);

        if (m_state.size > 0)
            m_image = new (std::nothrow) u8[m_state.size];

        if (!IsValidPointer(m_image))
            m_state.size = 0;
    }

    if (m_state.size > 0)
        G_SERIALIZE_ARRAY(serializer, m_image, m_state.size);

    u32 weak_count = m_weak_count;
    G_SERIALIZE(serializer, weak_count);

    if (serializer.IsLoading())
    {
        ClearWeakBytes();
        weak_count = MIN(weak_count, k_floppy_max_weak_bytes);

        if (weak_count > 0)
            m_weak = new (std::nothrow) FloppyImage_Weak[weak_count];

        m_weak_count = IsValidPointer(m_weak) ? weak_count : 0;
    }

    for (u32 i = 0; i < weak_count; i++)
    {
        u32 offset = i < m_weak_count ? m_weak[i].offset : 0;
        u8 value = i < m_weak_count ? m_weak[i].value : 0;
        G_SERIALIZE(serializer, offset);
        G_SERIALIZE(serializer, value);

        if (i < m_weak_count)
        {
            m_weak[i].offset = offset;
            m_weak[i].value = value;
        }
    }
}

void FloppyDisk::SanitizeState()
{
    if (!m_state.inserted || !FloppyImage::IsCanonical(m_image, m_state.size))
    {
        Eject();
        return;
    }

    m_state.media = (u8)MIN((int)m_state.media, (int)FLOPPY_MEDIA_ED);
    m_state.rpm = m_state.rpm == 360 ? 360 : 300;
    u32 kept = 0;

    for (u32 i = 0; i < m_weak_count; i++)
    {
        if (m_weak[i].offset < m_state.size && (kept == 0 || m_weak[i].offset > m_weak[kept - 1].offset))
            m_weak[kept++] = m_weak[i];
    }

    m_weak_count = kept;
}
