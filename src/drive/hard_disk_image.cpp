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
#include <errno.h>
#include <libchdr/chd.h>
#include "hard_disk_image.h"
#include "floppy_image.h"
#include "fat_image.h"
#include "../media/media_file.h"
#include "../media/chd_file_adapter.h"
#include "../media/crc.h"

static u64 s_last_session = 0;
static const u32 k_no_hunk = 0xFFFFFFFF;
static const u32 k_vhd_type_fixed = 2;
static const char k_vhd_cookie[] = "conectix";
static const u32 k_end_mark_size = 32;

static u64 new_session(void)
{
    u64 now = (u64)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    u64 session = ((now / 1000000) << 20) | (now % 1000000);
    s_last_session = MAX(session, s_last_session + 1);
    return s_last_session;
}

static chd_file* OpenHardDiskChd(const char* path, ChdFileAdapter* adapter, u32* blocks, chd_error* error,
    u32* geometry_heads = NULL, u32* geometry_sectors = NULL)
{
    chd_file* chd = NULL;
    *error = adapter->Open(path) ? chd_open_core_file(adapter->GetCoreFile(), CHD_OPEN_READ, NULL, &chd) :
        CHDERR_FILE_NOT_FOUND;

    if (*error != CHDERR_NONE)
        return NULL;

    const chd_header* header = chd_get_header(chd);
    char metadata[256] = { };
    int cylinders = 0;
    int heads = 0;
    int sectors = 0;
    int bytes = 0;
    *error = chd_get_metadata(chd, HARD_DISK_METADATA_TAG, 0, metadata, sizeof(metadata) - 1, NULL, NULL, NULL);

    if ((*error == CHDERR_NONE) && (sscanf(metadata, HARD_DISK_METADATA_FORMAT, &cylinders, &heads, &sectors, &bytes) == 4) &&
        (bytes == (int)k_hard_disk_block_size) && (cylinders > 0) && (heads > 0) && (sectors > 0) &&
        (header->hunkbytes != 0) && ((header->hunkbytes % k_hard_disk_block_size) == 0))
    {
        u64 total = MIN((u64)cylinders * heads * sectors, header->logicalbytes / k_hard_disk_block_size);

        if ((total != 0) && (total <= 0xFFFFFFFF))
        {
            *blocks = (u32)total;

            if (IsValidPointer(geometry_heads) && IsValidPointer(geometry_sectors))
            {
                *geometry_heads = (u32)heads;
                *geometry_sectors = (u32)sectors;
            }

            return chd;
        }
    }

    *error = CHDERR_INVALID_DATA;
    chd_close(chd);
    return NULL;
}

// A fixed VHD is the raw disk with a 512 byte footer after it, big endian
static bool ReadVhdFooter(const char* path, u32* blocks, u32* heads, u32* sectors)
{
    MediaFile* file = MediaFile::OpenFile(path);
    s64 size = IsValidPointer(file) ? file->GetSize() : 0;
    u8 footer[k_hard_disk_block_size];
    bool read = (size >= (s64)(2 * k_hard_disk_block_size)) &&
        file->ReadAt((u64)size - k_hard_disk_block_size, footer, k_hard_disk_block_size);
    SafeDelete(file);

    if (!read || (memcmp(footer, k_vhd_cookie, strlen(k_vhd_cookie)) != 0))
    {
        Error("Invalid VHD image %s", path);
        return false;
    }

    if (read_u32_be(footer + 60) != k_vhd_type_fixed)
    {
        Error("Only fixed VHD images are supported: %s", path);
        return false;
    }

    *blocks = (u32)MIN(((u64)size / k_hard_disk_block_size) - 1, (u64)0xFFFFFFFF);
    *heads = footer[58];
    *sectors = footer[59];
    return true;
}

HardDiskSource::~HardDiskSource()
{
}

HardDiskImage::HardDiskImage()
{
    InitPointer(m_file);
    InitPointer(m_source);
    InitPointer(m_chd_adapter);
    InitPointer(m_chd);
    m_hunk_index = k_no_hunk;
    m_blocks = 0;
    m_heads = 0;
    m_sectors = 0;
    m_write_protected = false;
    m_overlay_blocks = 0;
    m_write_count = 0;
    m_flush_failed = false;
    m_working_created = false;
    m_session = 0;
    m_next_write = 1;
    m_last_write = 0;
    m_previous_session = 0;
    m_previous_write = 0;
    m_resumed = false;
    m_journal_base = 0;
    m_flushed_write = 0;
    m_journal_start = 0;
    m_journal_count = 0;
}

HardDiskImage::~HardDiskImage()
{
    if (!Close())
        Discard();
}

bool HardDiskImage::Open(const char* path, bool write_protected, const char* working_path)
{
    if (!Close())
        return false;

    if (!IsValidPointer(path) || (path[0] == 0))
        return false;

    bool copy_on_write = IsValidPointer(working_path) && (working_path[0] != 0);
    bool working_copy = false;

    if (copy_on_write)
    {
        errno = 0;
        working_copy = MediaFile::Exists(working_path);

        if (!working_copy && (errno != 0) && (errno != ENOENT))
        {
            Error("Unable to check hard disk working copy %s", working_path);
            return false;
        }

        if (working_copy)
        {
            m_file = MediaFile::OpenFile(working_path, !write_protected);

            if (!IsValidPointer(m_file) && !write_protected)
            {
                m_file = MediaFile::OpenFile(working_path);
                write_protected = true;
            }

            if (!IsValidPointer(m_file))
            {
                Error("Unable to open hard disk working copy %s", working_path);
                return false;
            }

            Log("Hard disk working copy %s%s", working_path, write_protected ? ", write protected" : "");
        }
        else if (!write_protected)
            m_working_path = working_path;
    }

    if (!IsValidPointer(m_file) && ends_with_no_case(path, ".chd"))
    {
        if (!OpenChd(path))
            return false;

        write_protected = write_protected || m_working_path.empty();
    }
    else
    {
        if (!IsValidPointer(m_file))
            m_file = (write_protected || copy_on_write) ? NULL : MediaFile::OpenFile(path, true);

        if (!IsValidPointer(m_file))
        {
            m_file = MediaFile::OpenFile(path, false);
            write_protected = write_protected || !copy_on_write;
        }

        if (!IsValidPointer(m_file))
        {
            Error("Unable to open hard disk image %s", path);
            return false;
        }

        s64 size = m_file->GetSize();

        if ((size < (s64)k_hard_disk_block_size) || !m_file->CanSeek())
        {
            Error("Invalid hard disk image %s", path);
            SafeDelete(m_file);
            return false;
        }

        if ((size % k_hard_disk_block_size) != 0)
            Log("Hard disk image %s is not a whole number of 512 byte sectors, the last %d bytes are ignored", path,
                (int)(size % k_hard_disk_block_size));

        u64 blocks = (u64)size / k_hard_disk_block_size;
        m_blocks = (u32)MIN(blocks, (u64)0xFFFFFFFF);
    }

    u32 source_blocks = 0;

    if (working_copy && (!GetImageBlocks(path, &source_blocks) || (source_blocks != m_blocks)))
    {
        Error("Hard disk working copy %s doesn't match %s", working_path, path);
        Close();
        return false;
    }

    if (ends_with_no_case(path, ".vhd") && !ReadVhdFooter(path, &m_blocks, &m_heads, &m_sectors))
    {
        Close();
        return false;
    }

    if (ends_with_no_case(path, ".chd"))
        ReadChdGeometry(path);

    m_write_protected = write_protected;
    m_path = path;
    m_data_path = copy_on_write ? working_path : path;
    m_session = new_session();

    m_file_name = path_filename(m_path);
    return true;
}

bool HardDiskImage::Open(HardDiskSource* source, const char* path)
{
    if (!Close())
        return false;

    if (!IsValidPointer(source) || !IsValidPointer(path) || (source->GetBlocks() == 0))
        return false;

    m_source = source;
    m_blocks = source->GetBlocks();
    m_path = path;
    m_file_name = path_filename(trim_trailing_separators(m_path));
    m_session = new_session();
    return true;
}

bool HardDiskImage::Close()
{
    if ((m_overlay_blocks != 0) && !Flush())
        return false;

    Discard();
    return true;
}

void HardDiskImage::Discard()
{
    InitPointer(m_source);
    SafeDelete(m_file);
    CloseChd();
    m_path.clear();
    m_file_name.clear();
    m_working_path.clear();
    m_data_path.clear();
    m_blocks = 0;
    m_heads = 0;
    m_sectors = 0;
    m_write_protected = false;
    m_overlay_index.clear();
    m_overlay_lbas.clear();
    m_overlay.clear();
    m_overlay_blocks = 0;
    m_flush_failed = false;
    m_working_created = false;
    m_session = 0;
    m_next_write = 1;
    m_last_write = 0;
    m_previous_session = 0;
    m_previous_write = 0;
    m_resumed = false;
    m_journal_base = 0;
    m_flushed_write = 0;
    ClearJournal();
    std::vector<HardDiskJournalEntry>().swap(m_redo);
}

bool HardDiskImage::IsOpen() const
{
    return IsValidPointer(m_file) || IsValidPointer(m_chd) || IsValidPointer(m_source);
}

const char* HardDiskImage::GetPath() const
{
    return m_path.c_str();
}

const char* HardDiskImage::GetFileName() const
{
    return m_file_name.c_str();
}

u32 HardDiskImage::GetBlocks() const
{
    return m_blocks;
}

bool HardDiskImage::GetGeometry(u32* heads, u32* sectors) const
{
    *heads = m_heads;
    *sectors = m_sectors;
    return (m_heads != 0) && (m_sectors != 0);
}

bool HardDiskImage::IsWriteProtected() const
{
    return m_write_protected;
}

bool HardDiskImage::ReadBlock(u32 lba, u8* buffer)
{
    if (!IsOpen() || (lba >= m_blocks))
        return false;

    if (!m_overlay_index.empty() && (m_overlay_index[lba] != 0))
    {
        memcpy(buffer, &m_overlay[(size_t)(m_overlay_index[lba] - 1) * k_hard_disk_block_size], k_hard_disk_block_size);
        return true;
    }

    return ReadImage(lba, buffer, 1);
}

bool HardDiskImage::WriteBlock(u32 lba, const u8* buffer)
{
    if (!IsOpen() || m_write_protected || (lba >= m_blocks))
        return false;

    u8 old[k_hard_disk_block_size] = { };
    bool readable = ReadBlock(lba, old);

    if (readable && (memcmp(old, buffer, k_hard_disk_block_size) == 0))
        return true;

    Journal(lba, old, m_next_write, readable);
    m_redo.clear();
    m_last_write = m_next_write++;
    StoreBlock(lba, buffer);
    return true;
}

bool HardDiskImage::Flush()
{
    if (!IsOpen() || (m_overlay_blocks == 0))
        return true;

    bool copied = IsValidPointer(m_source) || (m_working_path.empty() ? IsValidPointer(m_file) : CreateWorkingCopy());
    std::vector<u32> lbas;
    m_flushed_write = m_next_write - 1;

    for (u32 slot = 0; slot < m_overlay_blocks; slot++)
    {
        if (m_overlay_index[m_overlay_lbas[slot]] == slot + 1)
            lbas.push_back(m_overlay_lbas[slot]);
    }

    std::sort(lbas.begin(), lbas.end());
    size_t i = 0;
    u32 count = 1;

    for (; copied && (i < lbas.size()); i += count)
    {
        u32 lba = lbas[i];
        u32 slot = m_overlay_index[lba];
        const u8* data = &m_overlay[(size_t)(slot - 1) * k_hard_disk_block_size];
        count = 1;

        while (!IsValidPointer(m_source) && (lba + count < m_blocks) && (m_overlay_index[lba + count] == slot + count))
            count++;

        if (IsValidPointer(m_source) ? !m_source->Store(lba, data) :
            !m_file->WriteAt((u64)lba * k_hard_disk_block_size, data, (u64)count * k_hard_disk_block_size))
            break;
    }

    bool synced = copied && (IsValidPointer(m_source) ? m_source->Sync() : m_file->Flush());

    if (!synced || (i < lbas.size()))
    {
        if (!m_flush_failed)
            Error("Unable to write hard disk image %s, its changes stay in memory", m_path.c_str());

        m_flush_failed = true;
        return false;
    }

    for (u32 slot = 0; slot < m_overlay_blocks; slot++)
        m_overlay_index[m_overlay_lbas[slot]] = 0;

    m_overlay_lbas.clear();
    m_overlay.clear();
    m_overlay_blocks = 0;
    m_flush_failed = false;
    return true;
}

bool HardDiskImage::Save(const char* path)
{
    if (!IsOpen() || !IsValidPointer(path) || (path[0] == 0))
        return false;

    std::string temporary;

    if (!MediaFile::CreateTemporary(path, &temporary))
        return false;

    bool ok = WriteImage(temporary.c_str()) && MediaFile::MoveIntoPlace(temporary.c_str(), path);

    if (!ok)
    {
        MediaFile::RemoveFile(temporary.c_str());
        Error("Unable to save the hard disk image %s", path);
        return false;
    }

    Log("Hard disk %s saved as %s", m_path.c_str(), path);
    return true;
}

u32 HardDiskImage::GetUnflushedBlocks() const
{
    return m_overlay_blocks;
}

u32 HardDiskImage::GetWriteCount() const
{
    return m_write_count;
}

u64 HardDiskImage::GetSession() const
{
    return ((m_last_write == 0) && (m_previous_session != 0)) ? m_previous_session : m_session;
}

u64 HardDiskImage::GetLastWrite() const
{
    return ((m_last_write == 0) && (m_previous_session != 0)) ? m_previous_write : m_last_write;
}

bool HardDiskImage::Restore(u64 session, u64 write)
{
    if (!IsOpen())
        return false;

    bool previous = (m_previous_session != 0) && (session == m_previous_session) && (write == m_previous_write);

    if (previous)
    {
        session = m_session;
        write = 0;
    }

    if (session != m_session)
        return false;

    bool restored = (write == m_last_write) || ((write < m_last_write) ? Undo(write) : Redo(write));
    m_resumed = m_resumed || (restored && previous);
    return restored;
}

bool HardDiskImage::IsResumed() const
{
    return m_resumed;
}

void HardDiskImage::SetPrevious(u64 session, u64 write)
{
    m_previous_session = session;
    m_previous_write = write;
}

bool HardDiskImage::SaveEndMark(const char* folder) const
{
    u8 data[k_end_mark_size];
    u64 size = 0;
    s64 modified = 0;

    if (!IsOpen() || m_data_path.empty() || !IsValidPointer(folder) || (folder[0] == 0) || (m_overlay_blocks != 0) ||
        !GetDataInfo(&size, &modified))
        return false;

    write_u64_le(data, GetSession());
    write_u64_le(data + 8, GetLastWrite());
    write_u64_le(data + 16, size);
    write_u64_le(data + 24, (u64)modified);
    return MediaFile::MakeDirectories(folder) && MediaFile::WriteFileAtomic(GetEndMarkPath(folder).c_str(), data, sizeof(data));
}

void HardDiskImage::LoadEndMark(const char* folder)
{
    std::string data;
    u64 size = 0;
    s64 modified = 0;

    if (!IsOpen() || m_data_path.empty() || !IsValidPointer(folder) || (folder[0] == 0) ||
        !MediaFile::ReadFile(GetEndMarkPath(folder).c_str(), k_end_mark_size, &data) || (data.size() != k_end_mark_size) ||
        !GetDataInfo(&size, &modified))
        return;

    const u8* bytes = (const u8*)data.data();

    if ((read_u64_le(bytes + 16) == size) && ((s64)read_u64_le(bytes + 24) == modified))
        SetPrevious(read_u64_le(bytes), read_u64_le(bytes + 8));
}

std::string HardDiskImage::GetEndMarkPath(const char* folder) const
{
    return path_join(folder, safe_file_name(m_file_name, "Disk") + "." + crc_key(m_path) + ".mark");
}

bool HardDiskImage::GetDataInfo(u64* size, s64* modified) const
{
    return MediaFile::GetFileInfo(m_data_path.c_str(), size, modified) ||
        ((m_data_path != m_path) && MediaFile::GetFileInfo(m_path.c_str(), size, modified));
}

bool HardDiskImage::CreateWorkingCopy()
{
    if (!m_working_created)
    {
        std::string temporary;

        if (!MediaFile::CreateTemporary(m_working_path, &temporary))
            return false;

        if (!WriteImage(temporary.c_str()) || !MediaFile::InstallNew(temporary.c_str(), m_working_path.c_str()))
        {
            MediaFile::RemoveFile(temporary.c_str());
            return false;
        }

        m_working_created = true;
    }

    MediaFile* file = MediaFile::OpenFile(m_working_path.c_str(), true);

    if (!IsValidPointer(file))
        return false;

    SafeDelete(m_file);
    CloseChd();
    m_file = file;
    Log("Hard disk working copy created: %s", m_working_path.c_str());
    m_working_path.clear();
    return true;
}

bool HardDiskImage::OpenChd(const char* path)
{
    chd_error error = CHDERR_NONE;
    m_chd_adapter = new ChdFileAdapter;
    m_chd = OpenHardDiskChd(path, m_chd_adapter, &m_blocks, &error);

    if (!IsValidPointer(m_chd))
    {
        Error("Unable to open hard disk CHD %s: %s", path, chd_error_string(error));
        SafeDelete(m_chd_adapter);
        m_blocks = 0;
        return false;
    }

    m_hunk.resize(chd_get_header(m_chd)->hunkbytes);
    m_hunk_index = k_no_hunk;
    return true;
}

// A working copy is a raw file, so this comes from the CHD whichever of them is open
void HardDiskImage::ReadChdGeometry(const char* path)
{
    ChdFileAdapter adapter;
    chd_error error = CHDERR_NONE;
    u32 blocks = 0;
    chd_file* chd = OpenHardDiskChd(path, &adapter, &blocks, &error, &m_heads, &m_sectors);

    if (IsValidPointer(chd))
        chd_close(chd);
}

void HardDiskImage::CloseChd()
{
    if (IsValidPointer(m_chd))
        chd_close(m_chd);

    InitPointer(m_chd);
    SafeDelete(m_chd_adapter);
    std::vector<u8>().swap(m_hunk);
    m_hunk_index = k_no_hunk;
}

bool HardDiskImage::ReadImage(u32 lba, u8* buffer, u32 count)
{
    if (IsValidPointer(m_source))
        return m_source->Read(lba, buffer, count);

    if (IsValidPointer(m_file))
        return m_file->ReadAt((u64)lba * k_hard_disk_block_size, buffer, (u64)count * k_hard_disk_block_size);

    u32 hunk_blocks = (u32)m_hunk.size() / k_hard_disk_block_size;

    for (u32 i = 0; i < count; i++)
    {
        u32 hunk = (lba + i) / hunk_blocks;

        if (hunk != m_hunk_index)
        {
            m_hunk_index = (chd_read(m_chd, hunk, m_hunk.data()) == CHDERR_NONE) ? hunk : k_no_hunk;

            if (m_hunk_index == k_no_hunk)
                return false;
        }

        memcpy(buffer + ((size_t)i * k_hard_disk_block_size),
            &m_hunk[(size_t)((lba + i) % hunk_blocks) * k_hard_disk_block_size], k_hard_disk_block_size);
    }

    return true;
}

bool HardDiskImage::ReadBlocks(u32 lba, u8* buffer, u32 count)
{
    bool read = ReadImage(lba, buffer, count);

    for (u32 i = 0; i < count; i++)
    {
        bool changed = !m_overlay_index.empty() && (m_overlay_index[lba + i] != 0);

        if ((!read || changed) && !ReadBlock(lba + i, buffer + ((size_t)i * k_hard_disk_block_size)))
            return false;
    }

    return true;
}

static bool WriteImageChunk(MediaFile* file, u64 offset, const u8* data, size_t size)
{
    static const u8 zero[4096] = { };
    size_t start = 0;

    for (size_t i = 0; i < size; i += sizeof(zero))
    {
        size_t length = MIN(sizeof(zero), size - i);

        if (memcmp(data + i, zero, length) != 0)
            continue;

        if ((i > start) && !file->WriteAt(offset + start, data + start, i - start))
            return false;

        start = i + length;
    }

    return (start == size) || file->WriteAt(offset + start, data + start, size - start);
}

bool HardDiskImage::WriteImage(const char* path)
{
    MediaFile* file = MediaFile::OpenNewFile(path, true);

    if (!IsValidPointer(file))
        return false;

    std::vector<u8> chunk(1024 * 1024);
    u32 chunk_blocks = (u32)chunk.size() / k_hard_disk_block_size;
    u8 zero[k_hard_disk_block_size] = { };
    bool ok = file->WriteAt((u64)(m_blocks - 1) * k_hard_disk_block_size, zero, k_hard_disk_block_size);

    for (u64 lba = 0; ok && (lba < m_blocks); lba += chunk_blocks)
    {
        u32 count = (u32)MIN((u64)chunk_blocks, m_blocks - lba);
        size_t size = (size_t)count * k_hard_disk_block_size;
        ok = ReadBlocks((u32)lba, chunk.data(), count) &&
            WriteImageChunk(file, lba * k_hard_disk_block_size, chunk.data(), size);
    }

    ok = file->Flush() && ok;
    SafeDelete(file);
    return ok;
}

void HardDiskImage::StoreBlock(u32 lba, const u8* buffer)
{
    if (m_overlay_index.empty())
        m_overlay_index.assign(m_blocks, 0);

    if (m_overlay_index[lba] == 0)
    {
        m_overlay.resize(m_overlay.size() + k_hard_disk_block_size);
        m_overlay_lbas.push_back(lba);
        m_overlay_index[lba] = ++m_overlay_blocks;
    }

    memcpy(&m_overlay[(size_t)(m_overlay_index[lba] - 1) * k_hard_disk_block_size], buffer, k_hard_disk_block_size);
    m_write_count++;
}

bool HardDiskImage::FindUndo(u64 write, u32* newer) const
{
    for (*newer = 0; *newer < m_journal_count; (*newer)++)
    {
        const HardDiskJournalEntry& entry =
            m_journal[(m_journal_start + m_journal_count - 1 - *newer) % k_hard_disk_journal_entries];

        if (entry.write <= write)
            break;

        if (!entry.readable && (entry.write <= m_flushed_write))
            return false;
    }

    return *newer == m_journal_count ? write == m_journal_base :
        m_journal[(m_journal_start + m_journal_count - 1 - *newer) % k_hard_disk_journal_entries].write == write;
}

bool HardDiskImage::FindRedo(u64 write, size_t* older) const
{
    size_t count = m_redo.size();
    *older = 0;

    while ((*older < count) && (m_redo[count - 1 - *older].write < write))
        (*older)++;

    return (*older < count) && (m_redo[count - 1 - *older].write == write);
}

bool HardDiskImage::Undo(u64 write)
{
    u32 newer = 0;

    if (!FindUndo(write, &newer))
        return false;

    HardDiskJournalEntry redo;
    bool keep = true;

    for (u32 i = 0; i < newer; i++)
    {
        m_journal_count--;
        const HardDiskJournalEntry& entry = m_journal[(m_journal_start + m_journal_count) % k_hard_disk_journal_entries];
        redo.write = entry.write;
        redo.lba = entry.lba;
        keep = keep && ReadBlock(entry.lba, redo.data);

        if (keep)
            m_redo.push_back(redo);
        else
            m_redo.clear();

        if (entry.readable)
            StoreBlock(entry.lba, entry.data);
        else
            m_overlay_index[entry.lba] = 0;
    }

    m_last_write = write;
    return true;
}

bool HardDiskImage::Redo(u64 write)
{
    size_t older = 0;

    if (!FindRedo(write, &older))
        return false;

    u8 current[k_hard_disk_block_size] = { };

    for (size_t i = 0; i <= older; i++)
    {
        HardDiskJournalEntry entry = m_redo.back();
        m_redo.pop_back();

        bool readable = ReadBlock(entry.lba, current);
        Journal(entry.lba, current, entry.write, readable);
        StoreBlock(entry.lba, entry.data);
    }

    m_last_write = write;
    return true;
}

void HardDiskImage::Journal(u32 lba, const u8* data, u64 write, bool readable)
{
    if (m_journal_count == k_hard_disk_journal_entries)
    {
        m_journal_base = m_journal[m_journal_start].write;
        m_journal_start = (m_journal_start + 1) % k_hard_disk_journal_entries;
        m_journal_count--;
    }

    u32 index = (m_journal_start + m_journal_count) % k_hard_disk_journal_entries;

    if (index == m_journal.size())
        m_journal.push_back(HardDiskJournalEntry());

    HardDiskJournalEntry& entry = m_journal[index];
    entry.write = write;
    entry.lba = lba;
    entry.readable = readable;
    memcpy(entry.data, data, k_hard_disk_block_size);
    m_journal_count++;
}

void HardDiskImage::ClearJournal()
{
    std::vector<HardDiskJournalEntry>().swap(m_journal);
    m_journal_start = 0;
    m_journal_count = 0;
}

bool HardDiskImage::IsImage(const char* path)
{
    if (!IsValidPointer(path))
        return false;

    if (ends_with_no_case(path, ".hdd") || ends_with_no_case(path, ".vhd") || (GetImageId(path) >= 0))
        return true;

    if (ends_with_no_case(path, ".chd"))
        return GetChdHash(path, NULL);

    if (!ends_with_no_case(path, ".hdm") && !ends_with_no_case(path, ".img"))
        return false;

    MediaFile* file = MediaFile::OpenFile(path);
    bool hard_disk = IsValidPointer(file) && (file->GetSize() > (s64)k_floppy_max_image_size);
    SafeDelete(file);
    return hard_disk;
}

int HardDiskImage::GetImageId(const char* path)
{
    size_t length = IsValidPointer(path) ? strlen(path) : 0;

    if ((length > 3) && (path[length - 3] == '.') && ((path[length - 2] | 0x20) == 'h') &&
        (path[length - 1] >= '0') && (path[length - 1] < '0' + GDOX_MAX_HARD_DISKS))
        return path[length - 1] - '0';

    return -1;
}

bool HardDiskImage::GetImageBlocks(const char* path, u32* blocks)
{
    if (ends_with_no_case(path, ".chd"))
    {
        ChdFileAdapter adapter;
        chd_error error = CHDERR_NONE;
        chd_file* chd = OpenHardDiskChd(path, &adapter, blocks, &error);

        if (!IsValidPointer(chd))
            return false;

        chd_close(chd);
        return true;
    }

    if (ends_with_no_case(path, ".vhd"))
    {
        u32 heads = 0;
        u32 sectors = 0;
        return ReadVhdFooter(path, blocks, &heads, &sectors);
    }

    MediaFile* file = MediaFile::OpenFile(path);
    s64 size = IsValidPointer(file) ? file->GetSize() : -1;
    SafeDelete(file);

    if (size < (s64)k_hard_disk_block_size)
        return false;

    *blocks = (u32)MIN((u64)size / k_hard_disk_block_size, (u64)0xFFFFFFFF);
    return true;
}

bool HardDiskImage::GetChdHash(const char* path, u32* hash)
{
    ChdFileAdapter adapter;
    chd_error error = CHDERR_NONE;
    u32 blocks = 0;
    chd_file* chd = IsValidPointer(path) ? OpenHardDiskChd(path, &adapter, &blocks, &error) : NULL;

    if (!IsValidPointer(chd))
        return false;

    if (IsValidPointer(hash))
    {
        const u8* sha1 = chd_get_header(chd)->sha1;
        *hash = read_u32_be(sha1);
    }

    chd_close(chd);
    return true;
}

bool HardDiskImage::Create(const char* path, u64 size, bool formatted)
{
    u64 min_size = formatted ? k_fat_min_size : k_hard_disk_block_size;

    if (!IsValidPointer(path) || (size < min_size) || (size > 0x7FFFFFFF))
        return false;

    if (formatted)
    {
        FatImage image;
        return image.Write(path, size);
    }

    MediaFile* file = MediaFile::OpenNewFile(path, true);

    if (!IsValidPointer(file))
    {
        Error("Unable to create hard disk image %s", path);
        return false;
    }

    u8 zero = 0;
    bool ok = file->WriteAt(size - 1, &zero, 1) && file->Flush();
    SafeDelete(file);

    if (!ok)
        Error("Unable to create hard disk image %s", path);

    return ok;
}
