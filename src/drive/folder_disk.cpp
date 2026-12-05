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

#include <stdarg.h>
#include <algorithm>
#include <set>
#include "folder_disk.h"
#include "dos_fs.h"
#include "../media/media_file.h"
#include "../media/media_zip.h"
#include "../media/crc.h"

static const u32 k_folder_disk_sector = 512;
static const u32 k_folder_disk_slot = 4 + k_folder_disk_sector;
static const u32 k_folder_disk_layout_magic = 0x4C584447;
static const u32 k_folder_disk_layout_version = 2;
static const u32 k_folder_disk_layout_header = 36;
static const u32 k_folder_disk_session_size = 16;
static const char k_folder_disk_folder[] = "Disk";
static const char k_folder_disk_changes[] = "Changes";
static const char k_folder_disk_layout[] = "Layout";
static const char k_folder_disk_lock[] = "Lock";
static const char k_folder_disk_session[] = "Session";
static const char k_folder_disk_saves[] = "Saves";
static const char k_folder_disk_base[] = ".base";
static const char k_folder_disk_history[] = "History";
static const char k_folder_disk_blobs[] = "Blobs";
static const char k_folder_disk_versions[] = "Versions";
static const char k_folder_disk_sessions[] = "Sessions";
static const char k_folder_disk_tree[] = ".tree";
static const char k_folder_disk_log[] = ".log";
static const char k_folder_disk_layout_copy[] = ".layout";
static const char k_folder_disk_staging[] = ".gdxtmp";
static const u32 k_folder_disk_mark = 0xFFFFFFFF;
static const u32 k_folder_disk_header = 0xFFFFFFFE;
static const u32 k_folder_disk_tree_magic = 0x54584447;
static const u32 k_folder_disk_tree_version = 2;
static const u32 k_folder_disk_tree_header = 16;
static const size_t k_folder_disk_history_sessions = 100;

enum FolderDisk_Content
{
    FOLDER_DISK_NONE = 0,
    FOLDER_DISK_HOST,
    FOLDER_DISK_TEMPORARY,
    FOLDER_DISK_BLOB
};

struct FolderDisk_Version
{
    u64 session;
    std::string blob;
    std::string target;
    s64 modified;
};

struct FolderDisk_TreeHead
{
    bool rebased;
    std::string archive;
    u64 archive_size;
    s64 archive_modified;
    std::vector<FolderDisk_Layer> layers;
};

static void put_u8(std::vector<u8>* out, u8 value)
{
    out->push_back(value);
}

static void put_u16(std::vector<u8>* out, u16 value)
{
    out->push_back((u8)value);
    out->push_back((u8)(value >> 8));
}

static void put_u32(std::vector<u8>* out, u32 value)
{
    put_u16(out, (u16)value);
    put_u16(out, (u16)(value >> 16));
}

static void put_u64(std::vector<u8>* out, u64 value)
{
    put_u32(out, (u32)value);
    put_u32(out, (u32)(value >> 32));
}

static void put_text(std::vector<u8>* out, const std::string& text)
{
    put_u16(out, (u16)text.size());
    out->insert(out->end(), text.begin(), text.end());
}

class FolderDiskReader
{
public:
    FolderDiskReader(const u8* data, size_t size)
    {
        m_data = data;
        m_size = size;
        m_offset = 0;
        m_ok = true;
    }

    bool IsOk() const
    {
        return m_ok;
    }

    bool AtEnd() const
    {
        return m_offset >= m_size;
    }

    u8 U8()
    {
        if (!Has(1))
            return 0;

        return m_data[m_offset++];
    }

    u16 U16()
    {
        u16 low = U8();
        return (u16)(low | (U8() << 8));
    }

    u32 U32()
    {
        u32 low = U16();
        return low | ((u32)U16() << 16);
    }

    u64 U64()
    {
        u64 low = U32();
        return low | ((u64)U32() << 32);
    }

    std::string Text()
    {
        u16 size = U16();

        if (!Has(size))
            return std::string();

        std::string text((const char*)m_data + m_offset, size);
        m_offset += size;
        return text;
    }

    void Bytes(u8* out, size_t size)
    {
        if (!Has(size))
            return;

        memcpy(out, m_data + m_offset, size);
        m_offset += size;
    }

private:
    bool Has(size_t size)
    {
        m_ok = m_ok && (m_offset <= m_size) && (size <= m_size - m_offset);
        return m_ok;
    }

    const u8* m_data;
    size_t m_size;
    size_t m_offset;
    bool m_ok;
};

static std::string session_name(u64 session)
{
    char name[17];
    snprintf(name, sizeof(name), "%016llX", (unsigned long long)session);
    return name;
}

static std::string blob_name(u32 crc, u32 adler, u64 size)
{
    char name[40];
    snprintf(name, sizeof(name), "%08X-%08X-%llX", crc, adler, (unsigned long long)size);
    return name;
}

static bool same_path(const std::string& a, const std::string& b)
{
#if defined(_WIN32)
    return strings_equal_ignore_case(path_forward_slashes(a), path_forward_slashes(b));
#else
    return a == b;
#endif
}

static bool append_file(const std::string& path, const std::vector<u8>& data)
{
    MediaFile* file = MediaFile::Exists(path.c_str()) ? MediaFile::OpenFile(path.c_str(), true) :
        MediaFile::OpenNewFile(path.c_str());
    s64 size = IsValidPointer(file) ? file->GetSize() : -1;
    bool ok = (size >= 0) && file->WriteAt((u64)size, data.data(), data.size()) && file->Flush();
    SafeDelete(file);
    return ok;
}

static void make_log_header(u8* record, u64 session, bool rebased)
{
    memset(record, 0, k_folder_disk_slot);
    write_u32_le(record, k_folder_disk_header);
    write_u64_le(record + 4, session);
    record[12] = rebased ? 1 : 0;
}

static bool log_headers(const std::string& path, std::vector<u64>* sessions, bool* rebased)
{
    MediaFile* log = MediaFile::OpenFile(path.c_str());
    s64 size = IsValidPointer(log) ? log->GetSize() : -1;
    u32 count = size > 0 ? (u32)(size / k_folder_disk_slot) : 0;
    bool ok = size >= 0;
    u8 record[13];
    sessions->clear();
    *rebased = false;

    for (u32 slot = 0; ok && (slot < count); slot++)
    {
        ok = log->ReadAt((u64)slot * k_folder_disk_slot, record, sizeof(record));

        if (ok && (read_u32_le(record) == k_folder_disk_header))
        {
            sessions->push_back(read_u64_le(record + 4));
            *rebased = record[12] != 0;
        }
    }

    SafeDelete(log);
    return ok;
}

static bool read_sessions(const std::string& path, std::vector<u64>* sessions)
{
    std::vector<u8> data;
    sessions->clear();

    if (!MediaFile::Exists(path.c_str()))
        return true;

    if (!MediaFile::ReadFile(path.c_str(), k_media_file_no_limit, &data, true))
        return false;

    for (size_t offset = 0; offset + 8 <= data.size(); offset += 8)
        sessions->push_back(read_u64_le(data.data() + offset));

    return true;
}

static bool starts_with_folder(const std::string& path, const std::string& folder, std::string* rest)
{
    if (folder.empty() || (path.size() <= folder.size() + 1) || (path.compare(0, folder.size(), folder) != 0) ||
        ((path[folder.size()] != '/') && (path[folder.size()] != '\\')))
        return false;

    *rest = path.substr(folder.size() + 1);
    return true;
}

static bool read_versions(const std::string& path, std::vector<FolderDisk_Version>* versions)
{
    std::vector<u8> data;
    versions->clear();

    if (!MediaFile::Exists(path.c_str()))
        return true;

    if (!MediaFile::ReadFile(path.c_str(), k_media_file_no_limit, &data, true))
        return false;

    FolderDiskReader reader(data.data(), data.size());

    while (!reader.AtEnd())
    {
        FolderDisk_Version version;
        version.session = reader.U64();
        version.blob = reader.Text();
        version.target = reader.Text();
        version.modified = (s64)reader.U64();

        if (!reader.IsOk())
            break;

        versions->push_back(version);
    }

    return true;
}

struct FolderDisk_Write
{
    size_t file;
    FolderDisk_Item item;
    std::string target;
};

class FolderDiskView : public MediaFile
{
public:
    FolderDiskView(FolderDisk* disk, const FatImage_Volume* volume, bool changes);
    bool Open(const char* path, bool writable);
    bool Create(const char* path);
    void Close();
    bool IsOpen() const;
    bool IsValid() const;
    bool CanSeek() const;
    s64 GetSize();
    s64 Tell();
    bool Seek(s64 offset);
    s64 Read(void* buffer, u64 size);
    s64 Write(const void* buffer, u64 size);
    bool Flush();

private:
    FolderDisk* m_disk;
    const FatImage_Volume* m_volume;
    bool m_changes;
    s64 m_position;
};

FolderDiskView::FolderDiskView(FolderDisk* disk, const FatImage_Volume* volume, bool changes)
{
    m_disk = disk;
    m_volume = volume;
    m_changes = changes;
    m_position = 0;
}

bool FolderDiskView::Open(const char* path, bool writable)
{
    UNUSED(path);
    UNUSED(writable);
    return false;
}

bool FolderDiskView::Create(const char* path)
{
    UNUSED(path);
    return false;
}

void FolderDiskView::Close()
{
}

bool FolderDiskView::IsOpen() const
{
    return true;
}

bool FolderDiskView::IsValid() const
{
    return true;
}

bool FolderDiskView::CanSeek() const
{
    return true;
}

s64 FolderDiskView::GetSize()
{
    return (s64)m_volume->blocks * k_folder_disk_sector;
}

s64 FolderDiskView::Tell()
{
    return m_position;
}

bool FolderDiskView::Seek(s64 offset)
{
    m_position = offset;
    return offset >= 0;
}

s64 FolderDiskView::Read(void* buffer, u64 size)
{
    u64 end = (u64)m_volume->blocks * k_folder_disk_sector;

    if ((m_position < 0) || ((u64)m_position >= end))
        return 0;

    size = MIN(size, end - (u64)m_position);
    u8* out = (u8*)buffer;
    u8 sector[k_folder_disk_sector];
    u64 done = 0;

    while (done < size)
    {
        u64 offset = (u64)m_position + done;
        u32 lba = (u32)(offset / k_folder_disk_sector);
        u32 skip = (u32)(offset % k_folder_disk_sector);

        if ((skip == 0) && ((size - done) >= k_folder_disk_sector))
        {
            u32 count = (u32)MIN((size - done) / k_folder_disk_sector, (u64)256);

            if (!m_disk->ReadVolume(*m_volume, lba, out + done, count, m_changes))
                return -1;

            done += (u64)count * k_folder_disk_sector;
            continue;
        }

        if (!m_disk->ReadVolume(*m_volume, lba, sector, 1, m_changes))
            return -1;

        u32 chunk = (u32)MIN((u64)(k_folder_disk_sector - skip), size - done);
        memcpy(out + done, sector + skip, chunk);
        done += chunk;
    }

    m_position += (s64)size;
    return (s64)size;
}

s64 FolderDiskView::Write(const void* buffer, u64 size)
{
    UNUSED(buffer);
    UNUSED(size);
    return -1;
}

bool FolderDiskView::Flush()
{
    return true;
}

static bool unlist(std::vector<std::string>* list, const std::string& path)
{
    bool found = false;

    for (size_t i = list->size(); i > 0; i--)
    {
        if (strings_equal_ignore_case((*list)[i - 1], path))
        {
            list->erase(list->begin() + (i - 1));
            found = true;
        }
    }

    return found;
}

static FatImage* build_folder_tree(const std::string& base, const std::string& saves, const std::string& label)
{
    FatImage* tree = new FatImage();

    if (!tree->AddFolder(base.c_str(), 0) ||
        (!saves.empty() && MediaFile::IsDirectory(saves.c_str()) && !tree->AddOverlay(saves.c_str(), false, 0)))
    {
        SafeDelete(tree);
        return NULL;
    }

    tree->FinishGame(label.c_str(), NULL);
    return tree;
}

FolderDisk::FolderDisk()
{
    InitPointer(m_tree);
    InitPointer(m_changes);
    m_log_slots = 0;
    m_log_session = 0;
    m_session = 0;
    m_marked = 0;
    m_rebased = false;
    m_prune = true;
    m_end_session = 0;
    m_end_write = 0;
    m_locked = false;
    m_left = false;
    m_resumed = true;
    m_volume.blocks = 0;
    m_recovery = FolderDisk_Result();
}

FolderDisk::~FolderDisk()
{
    Clear();
}

FolderDisk* FolderDisk::OpenSource(const char* source, const char* save_folder, const char* temp_folder,
    std::string* error)
{
    std::string path = trim_trailing_separators(source);
    bool zip = ends_with_no_case(path.c_str(), ".zip");
    std::string name = path_strip_extension(path_filename(path), ".zip");
    std::string key = crc_key(path + "|disk");
    std::string data = GetDataFolder(save_folder, name, key);
    std::string base = path;
    FolderDisk* disk = new FolderDisk();

    if (zip)
    {
        base = path_join(temp_folder, safe_file_name(name, "Disk") + "." + key);
        MediaFile::RemoveTree(base.c_str());
        MediaZip archive;

        if (!archive.Open(path.c_str()) || !archive.ExtractAll(base.c_str()))
        {
            *error = "Unable to unpack " + path;
            MediaFile::RemoveTree(base.c_str());
            SafeDelete(disk);
            return NULL;
        }
    }

    bool overlay = zip || !IsWritable(path);
    std::string saves = overlay ? path_join(data, k_folder_disk_saves) : std::string();
    std::vector<FolderDisk_Layer> layers(1);
    layers[0].folder = overlay ? saves : path;
    layers[0].deletions = overlay;
    bool ok = true;

    if (HasSession(data))
    {
        FatImage* tree = build_folder_tree(base, saves, name);
        ok = IsValidPointer(tree) && disk->Recover(tree, layers, data, zip ? base : std::string());
    }

    FatImage* tree = ok ? build_folder_tree(base, saves, name) : NULL;
    ok = ok && IsValidPointer(tree) && disk->Open(tree, layers, data, zip ? base : std::string(), k_fat_free_size, path);

    if (!ok)
    {
        *error = disk->GetError()[0] != 0 ? std::string(disk->GetError()) : "Unable to read " + path;

        if (zip)
            MediaFile::RemoveTree(base.c_str());

        SafeDelete(disk);
        return NULL;
    }

    if (zip)
        disk->SetTemporary(base);

    return disk;
}

std::string FolderDisk::GetDataFolder(const char* save_folder, const std::string& name, const std::string& key)
{
    return path_join(save_folder, safe_file_name(name, "Disk") + "." + key);
}

bool FolderDisk::IsWritable(const std::string& folder)
{
    std::string probe = path_join(folder, ".geardox_write_test");
    MediaFile* file = MediaFile::OpenNewFile(probe.c_str());
    bool writable = IsValidPointer(file) && file->WriteAt(0, "x", 1) && file->Flush();
    SafeDelete(file);
    MediaFile::RemoveFile(probe.c_str());
    return writable;
}

bool FolderDisk::HasSession(const std::string& data_folder)
{
    std::string path = path_join(path_join(data_folder, k_folder_disk_folder), k_folder_disk_changes);
    return MediaFile::Exists(path.c_str());
}

bool FolderDisk::Recover(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
    const std::string& temporary)
{
    Clear();
    m_tree = tree;
    m_layers = layers;
    m_data = data_folder;

    if (!TakeLock())
    {
        Fail("This disk is open in another Geardox: %s", GetLockPath().c_str());
        Clear();
        return false;
    }

    Log("The last session of %s wasn't written back, trying now", m_data.c_str());
    FolderDisk_Result recovery = FolderDisk_Result();
    u64 session = 0;
    u64 write = 0;
    LoadSession(&session, &write);
    std::vector<FolderDisk_Layer> recorded;
    std::string layout;
    std::string reason;
    bool rebased = false;
    m_temporary = temporary;
    FatImage* presented = LoadLogTree(&layout, &recorded, &rebased, &reason);
    m_temporary.clear();
    bool ok = IsValidPointer(presented) || !rebased;

    if (IsValidPointer(presented))
    {
        SafeDelete(m_tree);
        m_tree = presented;
        m_layers = recorded;
        m_rebased = rebased;
    }

    AddItems();

    if (!ok)
    {
        recovery.refused = true;
        recovery.notes.push_back("Its disk can't be rebuilt: " + reason);
    }
    else if (!(IsValidPointer(presented) ? LoadLayoutData(layout, false) : LoadLayout(false)) || !LoadChanges())
    {
        ok = false;
        recovery.refused = true;
        recovery.notes.push_back("The last session's layout can't be read: " + GetLayoutPath());
    }
    else
    {
        m_session = m_log_session;
        ok = WriteBack(session, write, &recovery);
    }

    SafeDelete(m_changes);

    if (ok)
    {
        Archive(m_session);
        MediaFile::RemoveFile(GetSessionPath().c_str());
        Prune();
    }
    else if (!recovery.refused)
        Fail("The last session's changes can't all be written back: %s",
            recovery.notes.empty() ? GetChangesPath().c_str() : recovery.notes.back().c_str());

    std::string error = m_error;
    Clear();
    m_recovery = recovery;
    m_error = error;
    return ok || recovery.refused;
}

bool FolderDisk::Open(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
    const std::string& temporary, u64 free_size, const std::string& path)
{
    FolderDisk_Result recovery = m_recovery;
    Clear();
    m_recovery = recovery;
    m_recovery.path = path;
    m_tree = tree;
    m_layers = layers;
    m_data = data_folder;
    m_path = path;

    if (!MediaFile::MakeDirectories(path_join(m_data, k_folder_disk_folder).c_str()))
        return Fail("Unable to make the folder %s", path_join(m_data, k_folder_disk_folder).c_str());

    if (!TakeLock())
        return Fail("This disk is open in another Geardox: %s", GetLockPath().c_str());

    if (HasSession(m_data))
    {
        std::vector<FolderDisk_Layer> recorded;
        std::string layout;
        std::string reason;
        bool rebased = false;
        m_temporary = temporary;
        FatImage* presented = LoadLogTree(&layout, &recorded, &rebased, &reason);
        m_temporary.clear();

        if (IsValidPointer(presented) || !rebased)
        {
            FatImage* today = m_tree;

            if (IsValidPointer(presented))
            {
                m_tree = presented;
                m_layers = recorded;
                m_rebased = rebased;
            }

            AddItems();

            if ((IsValidPointer(presented) ? LoadLayoutData(layout, true) : LoadLayout(true)) && LoadChanges())
            {
                if (IsValidPointer(presented))
                    SafeDelete(today);

                LoadSession(&m_end_session, &m_end_write);
                m_left = true;
                m_recovery.kept = true;
                Log("The last session's disk of %s is used as it was left", m_path.c_str());
                return true;
            }

            if (IsValidPointer(presented))
            {
                SafeDelete(m_tree);
                m_tree = today;
                m_layers = layers;
                m_rebased = false;
            }
        }
        else
            Log("The last session's disk of %s can't be rebuilt: %s", m_path.c_str(), reason.c_str());

        SetAside();
    }

    MediaFile::RemoveFile(GetSessionPath().c_str());
    AddItems();
    bool layout = LoadLayout(true);

    if (layout)
        return true;

    u64 size = m_tree->GetRequiredSize(free_size);

    if (size == 0)
        return Fail("The files don't fit in a FAT16 disk of 2015 MB: %s", m_path.c_str());

    if (!m_tree->Build(size, &m_volume))
        return Fail("Unable to lay out the disk of %s", m_path.c_str());

    AddItems();
    m_end_session = 0;
    m_end_write = 0;
    FolderDiskView view(this, &m_volume, false);
    FatImage disk;

    if (!disk.Read(&view) || !SaveLayout(disk, 0, 0))
        return Fail("Unable to write %s", GetLayoutPath().c_str());

    return true;
}

void FolderDisk::SetTemporary(const std::string& folder)
{
    m_temporary = folder;
}

void FolderDisk::Begin(u64 session)
{
    m_session = session;
    m_marked = 0;

    if (IsValidPointer(m_changes))
    {
        u8 header[k_folder_disk_slot];
        make_log_header(header, session, m_rebased);

        if (m_changes->WriteAt((u64)m_log_slots * k_folder_disk_slot, header, sizeof(header)))
            m_log_slots++;

        m_log_session = session;
    }

    std::vector<u64> sessions;
    std::vector<u8> record;
    std::string layout;
    std::string list = GetHistoryPath(k_folder_disk_sessions);
    put_u64(&record, session);
    bool ok = MediaFile::MakeDirectories(GetHistoryPath(k_folder_disk_blobs).c_str()) && read_sessions(list, &sessions) &&
        ((!sessions.empty() && (sessions.back() == session)) || append_file(list, record)) && RecordTree(session) &&
        MediaFile::ReadFile(GetLayoutPath().c_str(), k_media_file_no_limit, &layout) &&
        MediaFile::WriteFileAtomic(GetHistoryPath(session, k_folder_disk_layout_copy).c_str(), layout.data(),
        layout.size());

    if (!ok)
        Log("Unable to keep the history of %s: its states from this session won't load after it", m_path.c_str());
}

void FolderDisk::Mark(u64 session, u64 write)
{
    if ((m_session == 0) || (session != m_session) || (write == m_marked) || !IsValidPointer(m_changes))
        return;

    u8 record[k_folder_disk_slot] = { };
    write_u32_le(record, k_folder_disk_mark);
    write_u64_le(record + 4, write);

    if (m_changes->WriteAt((u64)m_log_slots * k_folder_disk_slot, record, sizeof(record)) && m_changes->Flush())
    {
        m_log_slots++;
        m_marked = write;
    }
}

static bool scan_log(MediaFile* log, u64 session, u64 write, u32 blocks, std::map<u32, u32>* slots)
{
    s64 size = log->GetSize();
    u32 count = size > 0 ? (u32)(size / k_folder_disk_slot) : 0;
    u64 current = 0;
    u8 record[12];

    for (u32 slot = 0; slot < count; slot++)
    {
        if (!log->ReadAt((u64)slot * k_folder_disk_slot, record, sizeof(record)))
            return false;

        u32 lba = read_u32_le(record);

        if (lba == k_folder_disk_header)
        {
            current = read_u64_le(record + 4);

            if ((current == session) && (write == 0))
                return true;
        }
        else if (lba == k_folder_disk_mark)
        {
            if ((current == session) && (read_u64_le(record + 4) == write))
                return true;
        }
        else if (IsValidPointer(slots) && (lba < blocks))
            (*slots)[lba] = slot;
    }

    return false;
}

bool FolderDisk::CanRebase(u64 session, u64 write, u32* blocks, std::string* reason)
{
    FolderDisk scratch;
    scratch.m_data = m_data;
    scratch.m_path = m_path;
    scratch.m_temporary = m_temporary;
    std::vector<FolderDisk_Layer> layers;
    bool ok = scratch.LoadPoint(session, write, &layers, reason);

    if (ok)
    {
        FolderDiskView view(&scratch, &scratch.m_volume, true);
        FatImage parser;
        ok = parser.Read(&view);
        *reason = ok ? *reason : std::string("the disk doesn't add up: ") + parser.GetReadError();
        *blocks = scratch.m_volume.blocks;
        parser.CloseRead();
    }

    scratch.m_temporary.clear();
    scratch.Clear();
    return ok;
}

bool FolderDisk::LoadPoint(u64 session, u64 write, std::vector<FolderDisk_Layer>* layers, std::string* reason)
{
    std::string layout;
    bool rebased = false;

    if (!MediaFile::Exists(GetHistoryPath(session, k_folder_disk_tree).c_str()) ||
        !MediaFile::ReadFile(GetHistoryPath(session, k_folder_disk_layout_copy).c_str(), k_media_file_no_limit, &layout))
    {
        *reason = "its session is no longer in the disk's history";
        return false;
    }

    m_tree = LoadTree(session, reason, layers, &rebased);

    if (!IsValidPointer(m_tree))
        return false;

    m_layers = *layers;
    AddItems();

    if (!LoadLayoutData(layout, true))
    {
        *reason = "its layout can't be read";
        return false;
    }

    if (!ReplayLog(session, write))
    {
        *reason = "the disk's history has no record of that moment";
        return false;
    }

    return true;
}

FatImage* FolderDisk::LoadLogTree(std::string* layout, std::vector<FolderDisk_Layer>* layers, bool* rebased,
    std::string* reason)
{
    std::vector<u64> sessions;

    if (!log_headers(GetChangesPath(), &sessions, rebased) || sessions.empty())
    {
        *reason = "its changes can't be read";
        return NULL;
    }

    bool flag = *rebased;
    u64 session = sessions.back();
    FatImage* tree = LoadTree(session, reason, layers, rebased);

    if (IsValidPointer(tree) && !MediaFile::ReadFile(GetHistoryPath(session, k_folder_disk_layout_copy).c_str(),
        k_media_file_no_limit, layout))
    {
        *reason = "its session is no longer in the disk's history";
        SafeDelete(tree);
    }

    if (!IsValidPointer(tree))
        *rebased = flag;

    return tree;
}

std::string FolderDisk::FindLog(u64 session) const
{
    std::vector<u64> sessions;
    std::vector<u64> headers;
    std::vector<std::string> logs;
    bool rebased = false;
    logs.push_back(GetChangesPath());
    logs.push_back(GetHistoryPath(session, k_folder_disk_log));

    if (read_sessions(GetHistoryPath(k_folder_disk_sessions), &sessions))
    {
        std::vector<u64>::const_iterator it = std::find(sessions.begin(), sessions.end(), session);

        while ((it != sessions.end()) && (++it != sessions.end()))
            logs.push_back(GetHistoryPath(*it, k_folder_disk_log));
    }

    for (size_t i = 0; i < logs.size(); i++)
    {
        if (MediaFile::Exists(logs[i].c_str()) && log_headers(logs[i], &headers, &rebased) &&
            (std::find(headers.begin(), headers.end(), session) != headers.end()))
            return logs[i];
    }

    return std::string();
}

void FolderDisk::TakeRebase(FolderDisk_Rebase* rebase)
{
    rebase->layers = m_layers;
    rebase->data = m_data;
    rebase->path = m_path;
    rebase->temporary = m_temporary;
    m_temporary.clear();
    m_prune = false;
}

static void make_short_name(const std::string& name, u8* short_name)
{
    memset(short_name, ' ', 11);
    size_t dot = name.find('.');
    std::string base = to_upper_ascii(name.substr(0, dot));
    std::string extension = dot == std::string::npos ? std::string() : to_upper_ascii(name.substr(dot + 1));
    memcpy(short_name, base.data(), MIN(base.size(), (size_t)8));
    memcpy(short_name + 8, extension.data(), MIN(extension.size(), (size_t)3));
}

FolderDisk* FolderDisk::Rebase(const FolderDisk_Rebase& rebase, u64 session, u64 write, std::string* error)
{
    FolderDisk scratch;
    scratch.m_data = rebase.data;
    scratch.m_path = rebase.path;
    scratch.m_temporary = rebase.temporary;
    std::vector<FolderDisk_Layer> layers;
    std::string reason;
    bool ok = scratch.LoadPoint(session, write, &layers, &reason);
    const FatImage* old = scratch.m_tree;
    FatImage* tree = NULL;

    FolderDiskView view(&scratch, &scratch.m_volume, true);
    FatImage parser;

    if (ok && !parser.Read(&view))
    {
        reason = std::string("the disk doesn't add up: ") + parser.GetReadError();
        ok = false;
    }

    if (ok)
    {
        tree = new FatImage();
        tree->SetRootLayer(old->GetEntry(0).layer);
        const std::vector<FatImage_File>& files = parser.GetFiles();
        std::vector<FatImage_Extent> extents;
        parser.GetSectorMap(&extents, true);
        std::map<std::string, FolderDisk_Item> items = scratch.m_items;
        std::map<std::string, u32> directories;
        std::string base_path;
        u32 base_index = 0;
        size_t next = 0;
        directories[""] = 0;

        for (std::map<std::string, FolderDisk_Item>::const_iterator it = items.begin(); it != items.end(); ++it)
        {
            if ((it->second.entry > 0) && ((u32)it->second.entry == old->GetBaseIndex()))
                base_path = it->first;
        }

        for (size_t i = 0; ok && (i < files.size()); i++)
        {
            const FatImage_File& file = files[i];
            bool touched = scratch.IsTouched(extents, &next, (int)i);
            std::map<std::string, FolderDisk_Item>::iterator found = items.find(file.path);
            bool known = (found != items.end()) && (found->second.directory == file.directory) && (found->second.entry > 0);
            size_t slash = file.path.find_last_of('\\');
            std::string parent = slash == std::string::npos ? std::string() : file.path.substr(0, slash);
            std::string name = slash == std::string::npos ? file.path : file.path.substr(slash + 1);
            std::map<std::string, u32>::const_iterator directory = directories.find(parent);
            FatImage_Entry entry = known ? old->GetEntry((u32)found->second.entry) : FatImage_Entry();
            FolderDisk_Item item = known ? found->second : FolderDisk_Item();
            std::string base;

            if ((directory == directories.end()) || (!known && !scratch.Route(file.path, &items, &item)))
            {
                reason = "no place for " + file.path;
                ok = false;
                break;
            }

            if (!known)
            {
                entry.name = name;
                make_short_name(name, entry.short_name);
                entry.host = item.host;
                entry.layer = item.layer;
                entry.source.clear();
                items[file.path] = item;
            }

            bool same = known && !touched && (item.size == file.size) && (item.date == file.date) &&
                (item.time == file.time) && (item.first_cluster == file.first_cluster);
            entry.directory = file.directory;
            entry.size = file.size;
            entry.date = file.date;
            entry.time = file.time;
            entry.attributes = file.attributes;
            entry.first_cluster = 0;

            if (!file.directory && !same)
            {
                std::string copy = scratch.GetHistoryPath("Rebase.tmp");
                std::string data;
                ok = parser.CopyOut(file, copy.c_str()) &&
                    MediaFile::ReadFile(copy.c_str(), k_media_file_no_limit, &data, true) &&
                    scratch.StoreBlob(data, &entry.source);
                MediaFile::RemoveFile(copy.c_str());
                reason = ok ? reason : "unable to keep " + file.path;
            }

            if (known)
                base = old->GetBase((u32)found->second.entry);

            u32 index = tree->AddRecorded(directory->second, entry, base.empty() ? NULL : &base);

            if (file.directory)
                directories[file.path] = index;

            if (file.path == base_path)
                base_index = index;
        }

        tree->SetBaseIndex(base_index);
        ok = ok && scratch.SaveLayout(parser, session, write);
        reason = ok ? reason : (reason.empty() ? std::string("unable to write its layout") : reason);
    }

    parser.CloseRead();
    scratch.m_temporary.clear();
    scratch.Clear();
    FolderDisk* disk = ok ? new FolderDisk() : NULL;
    u64 end_session = 0;
    u64 end_write = 0;

    if (ok && (!disk->Open(tree, layers, rebase.data, rebase.temporary, 0, rebase.path) ||
        !disk->GetEndMark(&end_session, &end_write) || (end_session != session) || (end_write != write)))
    {
        reason = disk->GetError()[0] != 0 ? std::string(disk->GetError()) : std::string("its layout doesn't match");
        SafeDelete(disk);
        ok = false;
    }
    else if (!ok)
        SafeDelete(tree);

    if (!ok)
    {
        *error = reason;
        return NULL;
    }

    disk->m_rebased = true;
    disk->SetTemporary(rebase.temporary);
    Log("The disk of %s is back as it was at session %s, write %llu", rebase.path.c_str(), session_name(session).c_str(),
        (unsigned long long)write);
    return disk;
}

FolderDisk* FolderDisk::Reopen(const FolderDisk_Rebase& rebase, u64 session, std::string* error)
{
    FolderDisk scratch;
    scratch.m_data = rebase.data;
    scratch.m_path = rebase.path;
    scratch.m_temporary = rebase.temporary;
    std::vector<FolderDisk_Layer> layers;
    bool rebased = false;
    FatImage* tree = scratch.LoadTree(session, error, &layers, &rebased);
    scratch.m_temporary.clear();

    if (!IsValidPointer(tree))
        return NULL;

    FolderDisk* disk = new FolderDisk();

    if (!disk->Open(tree, layers, rebase.data, rebase.temporary, 0, rebase.path))
    {
        *error = disk->GetError();
        SafeDelete(disk);
        return NULL;
    }

    disk->m_rebased = rebased;
    disk->SetTemporary(rebase.temporary);
    return disk;
}

static void list_preorder(const FatImage& tree, u32 directory, u32 parent, std::vector<u32>* indices,
    std::vector<u32>* parents)
{
    const std::vector<u32>& children = tree.GetEntry(directory).children;

    for (size_t i = 0; i < children.size(); i++)
    {
        indices->push_back(children[i]);
        parents->push_back(parent);

        if (tree.GetEntry(children[i]).directory)
            list_preorder(tree, children[i], (u32)indices->size(), indices, parents);
    }
}

bool FolderDisk::RecordTree(u64 session)
{
    std::vector<u32> indices;
    std::vector<u32> parents;
    std::vector<u8> raw;
    std::string blobs = GetHistoryPath(k_folder_disk_blobs);
    u32 base = 0;
    list_preorder(*m_tree, 0, 0, &indices, &parents);

    for (size_t i = 0; i < indices.size(); i++)
    {
        if (indices[i] == m_tree->GetBaseIndex())
            base = (u32)i + 1;
    }

    std::string archive = m_temporary.empty() ? std::string() : m_path;
    u64 archive_size = 0;
    s64 archive_modified = 0;

    if (!archive.empty() && !MediaFile::GetFileInfo(archive.c_str(), &archive_size, &archive_modified))
        return false;

    put_u8(&raw, m_rebased ? 1 : 0);
    put_text(&raw, archive);
    put_u64(&raw, archive_size);
    put_u64(&raw, (u64)archive_modified);
    put_u32(&raw, (u32)m_layers.size());

    for (size_t l = 0; l < m_layers.size(); l++)
    {
        put_text(&raw, m_layers[l].folder);
        put_u8(&raw, m_layers[l].deletions ? 1 : 0);
        put_u32(&raw, (u32)m_layers[l].names.size());

        for (size_t n = 0; n < m_layers[l].names.size(); n++)
            put_text(&raw, m_layers[l].names[n]);
    }

    put_u32(&raw, base);
    put_u8(&raw, m_tree->GetEntry(0).layer);
    put_u32(&raw, (u32)indices.size());

    for (size_t i = 0; i < indices.size(); i++)
    {
        const FatImage_Entry& entry = m_tree->GetEntry(indices[i]);
        put_u32(&raw, parents[i]);
        put_u8(&raw, entry.directory ? 1 : 0);
        put_u8(&raw, entry.attributes);
        put_u8(&raw, entry.layer);
        put_u16(&raw, entry.date);
        put_u16(&raw, entry.time);
        put_u64(&raw, entry.size);
        raw.insert(raw.end(), entry.short_name, entry.short_name + sizeof(entry.short_name));
        put_text(&raw, entry.name);
        put_text(&raw, entry.host);
        std::string rest;
        u64 size = 0;
        s64 modified = 0;

        if (entry.directory)
            put_u8(&raw, FOLDER_DISK_NONE);
        else if (entry.memory >= 0)
        {
            std::string data;
            std::string blob;

            if (!m_tree->GetEntryData(indices[i], &data) || !StoreBlob(data, &blob))
                return false;

            put_u8(&raw, FOLDER_DISK_BLOB);
            put_text(&raw, path_filename(blob));
        }
        else if (starts_with_folder(entry.source, blobs, &rest))
        {
            put_u8(&raw, FOLDER_DISK_BLOB);
            put_text(&raw, rest);
        }
        else if (starts_with_folder(entry.source, m_temporary, &rest))
        {
            put_u8(&raw, FOLDER_DISK_TEMPORARY);
            put_text(&raw, rest);
        }
        else
        {
            MediaFile::GetFileInfo(entry.source.c_str(), &size, &modified);
            put_u8(&raw, FOLDER_DISK_HOST);
            put_text(&raw, entry.source);
            put_u64(&raw, (u64)modified);
        }

        const std::string& text = m_tree->GetBase(indices[i]);
        std::string blob;

        if (!text.empty() && !StoreBlob(text, &blob))
            return false;

        put_text(&raw, text.empty() ? std::string() : path_filename(blob));
    }

    mz_ulong packed_size = mz_compressBound((mz_ulong)raw.size());
    std::vector<u8> out(k_folder_disk_tree_header + packed_size);

    if (mz_compress2(out.data() + k_folder_disk_tree_header, &packed_size, raw.data(), (mz_ulong)raw.size(),
        MZ_DEFAULT_LEVEL) != MZ_OK)
        return false;

    write_u32_le(out.data(), k_folder_disk_tree_magic);
    write_u32_le(out.data() + 4, k_folder_disk_tree_version);
    write_u32_le(out.data() + 8, (u32)raw.size());
    write_u32_le(out.data() + 12, (u32)packed_size);
    out.resize(k_folder_disk_tree_header + packed_size);
    return MediaFile::WriteFileAtomic(GetHistoryPath(session, k_folder_disk_tree).c_str(), out.data(), out.size());
}

static bool read_tree(const std::string& path, std::vector<u8>* raw)
{
    std::vector<u8> data;

    if (!MediaFile::ReadFile(path.c_str(), k_media_file_no_limit, &data) || (data.size() < k_folder_disk_tree_header) ||
        (read_u32_le(data.data()) != k_folder_disk_tree_magic) ||
        (read_u32_le(data.data() + 4) != k_folder_disk_tree_version))
        return false;

    mz_ulong raw_size = read_u32_le(data.data() + 8);
    u32 packed_size = read_u32_le(data.data() + 12);
    raw->resize((size_t)raw_size);

    return (packed_size <= data.size() - k_folder_disk_tree_header) &&
        (mz_uncompress(raw->data(), &raw_size, data.data() + k_folder_disk_tree_header, packed_size) == MZ_OK) &&
        (raw_size == raw->size());
}

static void read_tree_head(FolderDiskReader* reader, FolderDisk_TreeHead* head)
{
    head->rebased = reader->U8() != 0;
    head->archive = reader->Text();
    head->archive_size = reader->U64();
    head->archive_modified = (s64)reader->U64();
    u32 count = reader->U32();
    head->layers.clear();

    for (u32 l = 0; reader->IsOk() && (l < count); l++)
    {
        FolderDisk_Layer layer;
        layer.folder = reader->Text();
        layer.deletions = reader->U8() != 0;
        u32 names = reader->U32();

        for (u32 n = 0; reader->IsOk() && (n < names); n++)
            layer.names.push_back(reader->Text());

        head->layers.push_back(layer);
    }
}

FatImage* FolderDisk::LoadTree(u64 session, std::string* reason, std::vector<FolderDisk_Layer>* layers, bool* rebased)
{
    std::vector<u8> raw;
    std::vector<FolderDisk_Version> versions;
    std::vector<u64> sessions;

    if (!read_tree(GetHistoryPath(session, k_folder_disk_tree), &raw) ||
        !read_versions(GetHistoryPath(k_folder_disk_versions), &versions) ||
        !read_sessions(GetHistoryPath(k_folder_disk_sessions), &sessions))
    {
        *reason = "the disk's history can't be read";
        return NULL;
    }

    std::map<u64, size_t> order;

    for (size_t i = 0; i < sessions.size(); i++)
        order[sessions[i]] = i;

    std::map<u64, size_t>::const_iterator own = order.find(session);
    FolderDiskReader reader(raw.data(), raw.size());
    FolderDisk_TreeHead head;
    read_tree_head(&reader, &head);
    *rebased = head.rebased;
    *layers = head.layers;
    u64 archive_size = 0;
    s64 archive_modified = 0;

    if (own == order.end())
    {
        *reason = "its session is no longer in the disk's history";
        return NULL;
    }

    if (!head.archive.empty() && (!MediaFile::GetFileInfo(head.archive.c_str(), &archive_size, &archive_modified) ||
        (archive_size != head.archive_size) || (archive_modified != head.archive_modified)))
    {
        *reason = head.archive + " changed outside Geardox";
        return NULL;
    }

    u32 base = reader.U32();
    u8 root_layer = reader.U8();
    u32 count = reader.U32();
    FatImage* tree = new FatImage();
    std::vector<u32> indices(1, 0);
    std::string blobs = GetHistoryPath(k_folder_disk_blobs);
    tree->SetRootLayer(root_layer);

    for (u32 i = 0; reader.IsOk() && (i < count); i++)
    {
        FatImage_Entry entry = FatImage_Entry();
        u32 parent = reader.U32();
        entry.directory = reader.U8() != 0;
        entry.attributes = reader.U8();
        entry.layer = reader.U8();
        entry.date = reader.U16();
        entry.time = reader.U16();
        entry.size = reader.U64();
        reader.Bytes(entry.short_name, sizeof(entry.short_name));
        entry.name = reader.Text();
        entry.host = reader.Text();
        u8 content = reader.U8();
        std::string where = content != FOLDER_DISK_NONE ? reader.Text() : std::string();
        s64 modified = content == FOLDER_DISK_HOST ? (s64)reader.U64() : 0;
        std::string base_blob = reader.Text();
        std::string base;
        bool versioned = false;
        bool edited = false;
        u64 size = 0;
        s64 time = 0;

        if (!reader.IsOk() || (parent >= indices.size()))
            break;

        if (content == FOLDER_DISK_BLOB)
            entry.source = path_join(blobs, where);
        else if (content == FOLDER_DISK_TEMPORARY)
            entry.source = path_join(m_temporary, where);
        else if (content == FOLDER_DISK_HOST)
        {
            entry.source = where;

            for (size_t v = 0; !versioned && (v < versions.size()); v++)
            {
                std::map<u64, size_t>::const_iterator at = order.find(versions[v].session);
                bool later = (at != order.end()) && (at->second >= own->second);

                if (later && same_path(versions[v].target, where))
                {
                    versioned = true;
                    edited = versions[v].modified != modified;
                    entry.source = path_join(blobs, versions[v].blob);
                }
            }
        }

        bool checked = (content == FOLDER_DISK_NONE) || (MediaFile::GetFileInfo(entry.source.c_str(), &size, &time) &&
            (size == entry.size) && ((content != FOLDER_DISK_HOST) || versioned || (time == modified)));

        if (edited || !checked || (!base_blob.empty() && !MediaFile::ReadFile(path_join(blobs, base_blob).c_str(),
            k_media_file_no_limit, &base, true)))
        {
            *reason = (content == FOLDER_DISK_HOST) && (edited || !versioned) ? where + " changed outside Geardox" :
                "the disk's history misses a file";
            SafeDelete(tree);
            return NULL;
        }

        indices.push_back(tree->AddRecorded(indices[parent], entry, base_blob.empty() ? NULL : &base));
    }

    if (!reader.IsOk() || (indices.size() != (size_t)count + 1) || (base >= indices.size()))
    {
        *reason = "the disk's history can't be read";
        SafeDelete(tree);
        return NULL;
    }

    tree->SetBaseIndex(indices[base]);
    return tree;
}

bool FolderDisk::ReplayLog(u64 session, u64 write)
{
    SafeDelete(m_changes);
    m_slots.clear();
    std::string log = FindLog(session);

    if (log.empty())
        return write == 0;

    m_changes = MediaFile::OpenFile(log.c_str());
    return IsValidPointer(m_changes) && scan_log(m_changes, session, write, m_volume.blocks, &m_slots);
}

bool FolderDisk::StoreBlob(const std::string& data, std::string* path)
{
    u32 crc = CalculateCRC32(0, data.data(), data.size());
    u32 adler = (u32)mz_adler32(MZ_ADLER32_INIT, (const u8*)data.data(), data.size());
    std::string folder = GetHistoryPath(k_folder_disk_blobs);
    std::string name = blob_name(crc, adler, data.size());

    for (u32 copy = 0; ; copy++)
    {
        std::string stored;
        *path = path_join(folder, copy == 0 ? name : name + format_string(".%u", copy));

        if (!MediaFile::Exists(path->c_str()))
            return MediaFile::MakeDirectories(folder.c_str()) &&
                MediaFile::WriteFileAtomic(path->c_str(), data.data(), data.size());

        if (!MediaFile::ReadFile(path->c_str(), k_media_file_no_limit, &stored, true))
            return false;

        if (stored == data)
            return true;
    }
}

bool FolderDisk::SaveVersion(const std::string& target)
{
    std::string data;
    std::string blob;
    u64 size = 0;
    s64 modified = 0;

    if ((m_session == 0) || !MediaFile::GetFileInfo(target.c_str(), &size, &modified))
        return true;

    if (!MediaFile::ReadFile(target.c_str(), k_media_file_no_limit, &data, true) || !StoreBlob(data, &blob))
        return false;

    std::vector<u8> record;
    put_u64(&record, m_session);
    put_text(&record, path_filename(blob));
    put_text(&record, target);
    put_u64(&record, (u64)modified);
    return append_file(GetHistoryPath(k_folder_disk_versions), record);
}

bool FolderDisk::Archive(u64 session)
{
    SafeDelete(m_changes);
    std::string log = GetHistoryPath(session, k_folder_disk_log);

    if ((session == 0) || !MediaFile::Exists(GetChangesPath().c_str()))
        return true;

    MediaFile::RemoveFile(log.c_str());

    if (MediaFile::MakeDirectories(GetHistoryPath("").c_str()) &&
        MediaFile::RenameFile(GetChangesPath().c_str(), log.c_str()))
        return true;

    Log("Unable to keep %s in the disk's history", GetChangesPath().c_str());
    return false;
}

static void tree_blobs(const std::string& path, std::set<std::string>* blobs)
{
    std::vector<u8> raw;

    if (!read_tree(path, &raw))
        return;

    FolderDiskReader reader(raw.data(), raw.size());
    FolderDisk_TreeHead head;
    read_tree_head(&reader, &head);
    reader.U32();
    reader.U8();
    u32 count = reader.U32();
    u8 skipped[11];

    for (u32 i = 0; reader.IsOk() && (i < count); i++)
    {
        reader.U32();
        reader.U8();
        reader.U8();
        reader.U8();
        reader.U16();
        reader.U16();
        reader.U64();
        reader.Bytes(skipped, sizeof(skipped));
        reader.Text();
        reader.Text();
        u8 content = reader.U8();
        std::string where = content != FOLDER_DISK_NONE ? reader.Text() : std::string();

        if (content == FOLDER_DISK_HOST)
            reader.U64();

        std::string base = reader.Text();

        if (content == FOLDER_DISK_BLOB)
            blobs->insert(where);

        if (!base.empty())
            blobs->insert(base);
    }
}

void FolderDisk::Prune()
{
    std::vector<u64> sessions;
    std::string list = GetHistoryPath(k_folder_disk_sessions);
    size_t recorded = 0;
    size_t cut = 0;

    if (!read_sessions(list, &sessions))
        return;

    for (size_t i = sessions.size(); (cut == 0) && (i > 0); i--)
    {
        if (MediaFile::Exists(GetHistoryPath(sessions[i - 1], k_folder_disk_tree).c_str()))
            recorded++;

        if (recorded > k_folder_disk_history_sessions)
            cut = i;
    }

    if (cut == 0)
        return;

    for (size_t i = 0; i < cut; i++)
    {
        MediaFile::RemoveFile(GetHistoryPath(sessions[i], k_folder_disk_tree).c_str());
        MediaFile::RemoveFile(GetHistoryPath(sessions[i], k_folder_disk_layout_copy).c_str());
        MediaFile::RemoveFile(GetHistoryPath(sessions[i], k_folder_disk_log).c_str());
    }

    sessions.erase(sessions.begin(), sessions.begin() + cut);
    std::set<u64> kept(sessions.begin(), sessions.end());
    std::vector<u8> order;

    for (size_t i = 0; i < sessions.size(); i++)
        put_u64(&order, sessions[i]);

    std::vector<FolderDisk_Version> versions;
    std::vector<u8> records;
    std::set<std::string> used;

    if (!MediaFile::WriteFileAtomic(list.c_str(), order.data(), order.size()) ||
        !read_versions(GetHistoryPath(k_folder_disk_versions), &versions))
        return;

    for (size_t i = 0; i < versions.size(); i++)
    {
        if (kept.count(versions[i].session) == 0)
            continue;

        put_u64(&records, versions[i].session);
        put_text(&records, versions[i].blob);
        put_text(&records, versions[i].target);
        put_u64(&records, (u64)versions[i].modified);
        used.insert(versions[i].blob);
    }

    if (!MediaFile::WriteFileAtomic(GetHistoryPath(k_folder_disk_versions).c_str(), records.data(), records.size()))
        return;

    for (size_t i = 0; i < sessions.size(); i++)
        tree_blobs(GetHistoryPath(sessions[i], k_folder_disk_tree), &used);

    std::vector<std::string> blob_folders;
    std::vector<std::string> blob_files;

    if (!MediaFile::ListDirectory(GetHistoryPath(k_folder_disk_blobs).c_str(), blob_folders, blob_files))
        return;

    for (size_t i = 0; i < blob_files.size(); i++)
    {
        if (used.count(blob_files[i]) == 0)
            MediaFile::RemoveFile(path_join(GetHistoryPath(k_folder_disk_blobs), blob_files[i]).c_str());
    }
}

bool FolderDisk::Close(u64 session, u64 write, bool resumed, FolderDisk_Result* result)
{
    *result = FolderDisk_Result();
    m_resumed = resumed;

    if (!IsValidPointer(m_tree))
        return true;

    bool changed = IsValidPointer(m_changes) && !m_slots.empty();
    bool ok = true;

    if (changed)
        ok = WriteBack(session, write, result);
    else
    {
        FolderDiskView view(this, &m_volume, false);
        FatImage parser;
        bool same = !m_rebased && (session == m_end_session) && (write == m_end_write);
        ok = same || !parser.Read(&view) || SaveLayout(parser, m_rebased ? 0 : session, m_rebased ? 0 : write);
        result->done = ok;
    }

    if (ok)
        Mark(session, write);

    SafeDelete(m_changes);
    result->path = m_path;

    if (ok)
    {
        Archive(m_session);
        MediaFile::RemoveFile(GetSessionPath().c_str());

        if (m_prune)
            Prune();
    }
    else if (changed)
    {
        result->kept = true;
        SaveSession(session, write);
        Log("The changes of %s stay in %s, the next launch tries again: %s", m_path.c_str(), GetChangesPath().c_str(),
            result->notes.empty() ? "" : result->notes.back().c_str());
    }

    Clear();
    return ok;
}

void FolderDisk::Discard()
{
    Clear();
}

bool FolderDisk::GetEndMark(u64* session, u64* write) const
{
    *session = m_end_session;
    *write = m_end_write;
    return m_end_session != 0;
}

const char* FolderDisk::GetPath() const
{
    return m_path.c_str();
}

const char* FolderDisk::GetDataFolder() const
{
    return m_data.c_str();
}

const FolderDisk_Result& FolderDisk::GetRecovery() const
{
    return m_recovery;
}

const char* FolderDisk::DescribeRecovery(const FolderDisk_Result& recovery)
{
    if (recovery.done)
        return "The last session's changes were saved";

    if (recovery.refused)
        return recovery.kept ? "The last session's disk didn't add up, it goes on as it was left" :
            "The last session's changes weren't saved";

    return NULL;
}

const char* FolderDisk::GetError() const
{
    return m_error.c_str();
}

u32 FolderDisk::GetLeftOut() const
{
    return IsValidPointer(m_tree) ? m_tree->GetLeftOut() : 0;
}

std::string FolderDisk::GetHostPath(const std::string& dos_path) const
{
    std::map<std::string, FolderDisk_Item>::const_iterator found = m_items.find(to_upper_ascii(dos_path));

    if ((found == m_items.end()) || (found->second.layer >= m_layers.size()))
        return std::string();

    if ((found->second.entry >= 0) && !m_tree->GetEntry((u32)found->second.entry).source.empty())
        return m_tree->GetEntry((u32)found->second.entry).source;

    return path_join(m_layers[found->second.layer].folder, found->second.host);
}

u32 FolderDisk::GetBlocks() const
{
    return m_volume.blocks;
}

bool FolderDisk::Read(u32 lba, u8* buffer, u32 count)
{
    if (!IsValidPointer(m_tree) || ((u64)lba + count > m_volume.blocks))
        return false;

    return ReadVolume(m_volume, lba, buffer, count, true);
}

bool FolderDisk::Store(u32 lba, const u8* buffer)
{
    if (m_left)
        MediaFile::RemoveFile(GetSessionPath().c_str());

    m_left = false;

    if (!IsValidPointer(m_changes))
    {
        m_changes = MediaFile::OpenNewFile(GetChangesPath().c_str());
        u8 header[k_folder_disk_slot];
        make_log_header(header, m_session, m_rebased);

        if (!IsValidPointer(m_changes) || !m_changes->WriteAt(0, header, sizeof(header)))
        {
            SafeDelete(m_changes);
            return false;
        }

        m_log_slots = 1;
        m_log_session = m_session;
    }

    u8 record[k_folder_disk_slot];
    write_u32_le(record, lba);
    memcpy(record + 4, buffer, k_folder_disk_sector);

    if (!m_changes->WriteAt((u64)m_log_slots * k_folder_disk_slot, record, sizeof(record)))
        return false;

    m_slots[lba] = m_log_slots++;
    return true;
}

bool FolderDisk::Sync()
{
    return !IsValidPointer(m_changes) || m_changes->Flush();
}

bool FolderDisk::ReadVolume(const FatImage_Volume& volume, u32 lba, u8* buffer, u32 count, bool changes)
{
    bool ok = true;
    memset(buffer, 0, (size_t)count * k_folder_disk_sector);
    const std::vector<FatImage_Run>& runs = volume.runs;
    u32 end = lba + count;
    size_t low = 0;
    size_t high = runs.size();

    while (low < high)
    {
        size_t middle = (low + high) / 2;

        if (runs[middle].first + runs[middle].count <= lba)
            low = middle + 1;
        else
            high = middle;
    }

    for (size_t i = low; (i < runs.size()) && (runs[i].first < end); i++)
    {
        const FatImage_Run& run = runs[i];
        u32 first = MAX(lba, run.first);
        u32 last = MIN(end, run.first + run.count);

        if (first >= last)
            continue;

        u8* out = buffer + ((size_t)(first - lba) * k_folder_disk_sector);
        u64 offset = run.offset + ((u64)(first - run.first) * k_folder_disk_sector);
        u32 size = (last - first) * k_folder_disk_sector;

        if (run.entry < 0)
            memcpy(out, volume.metadata.data() + offset, size);
        else if (IsValidPointer(m_tree) && !m_tree->ReadEntryAt((u32)run.entry, offset, out, size))
        {
            for (u32 j = first; j < last; j++)
            {
                u32 skip = (j - first) * k_folder_disk_sector;

                if (!changes || (m_slots.find(j) == m_slots.end()))
                    ok = m_tree->ReadEntryAt((u32)run.entry, offset + skip, out + skip, k_folder_disk_sector) && ok;
            }
        }
    }

    if (!changes)
        return ok;

    for (std::map<u32, FolderDisk_Rest>::const_iterator it = m_rest.lower_bound(lba); (it != m_rest.end()) &&
        (it->first < end); ++it)
    {
        memcpy(buffer + ((size_t)(it->first - lba) * k_folder_disk_sector) + it->second.skip,
            m_volume.metadata.data() + it->second.offset + it->second.skip, k_folder_disk_sector - it->second.skip);
    }

    if (!IsValidPointer(m_changes))
        return ok;

    for (std::map<u32, u32>::const_iterator it = m_slots.lower_bound(lba); (it != m_slots.end()) && (it->first < end); ++it)
    {
        ok = m_changes->ReadAt(((u64)it->second * k_folder_disk_slot) + 4,
            buffer + ((size_t)(it->first - lba) * k_folder_disk_sector), k_folder_disk_sector) && ok;
    }

    return ok;
}

bool FolderDisk::Fail(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    m_error = vformat_string(format, args);
    va_end(args);
    Log("%s", m_error.c_str());
    return false;
}

bool FolderDisk::IsLockedElsewhere(const std::string& data_folder)
{
    return MediaFile::IsLockedElsewhere(path_join(path_join(data_folder, k_folder_disk_folder), k_folder_disk_lock).c_str());
}

bool FolderDisk::TakeLock()
{
    m_locked = MediaFile::TakeLock(GetLockPath().c_str());
    return m_locked;
}

void FolderDisk::ReleaseLock()
{
    if (m_locked)
        MediaFile::RemoveFile(GetLockPath().c_str());

    m_locked = false;
}

void FolderDisk::Clear()
{
    SafeDelete(m_changes);
    m_slots.clear();
    m_log_slots = 0;
    m_log_session = 0;
    m_session = 0;
    m_marked = 0;
    m_rebased = false;
    m_prune = true;
    m_rest.clear();
    ReleaseLock();

    if (!m_temporary.empty())
        MediaFile::RemoveTree(m_temporary.c_str());

    m_temporary.clear();
    SafeDelete(m_tree);
    m_layers.clear();
    m_data.clear();
    m_path.clear();
    m_volume = FatImage_Volume();
    m_volume.blocks = 0;
    m_items.clear();
    m_end_session = 0;
    m_end_write = 0;
    m_left = false;
    m_resumed = true;
    m_recovery = FolderDisk_Result();
    m_error.clear();
}

void FolderDisk::AddItems()
{
    std::vector<FatImage_Listed> listed;
    m_tree->ListEntries(&listed);
    m_items.clear();
    FolderDisk_Item root = FolderDisk_Item();
    root.entry = 0;
    root.directory = true;
    root.layer = m_tree->GetEntry(0).layer;
    m_items[""] = root;

    for (size_t i = 0; i < listed.size(); i++)
    {
        const FatImage_Entry& entry = m_tree->GetEntry(listed[i].index);
        bool base = listed[i].index == m_tree->GetBaseIndex();
        FolderDisk_Item item = FolderDisk_Item();
        item.entry = (int)listed[i].index;
        item.directory = entry.directory;
        item.size = (u32)entry.size;
        item.date = entry.date;
        item.time = entry.time;
        item.first_cluster = entry.first_cluster;
        item.layer = entry.layer;
        item.host = base ? std::string() : listed[i].host_path;
        item.children = item.host;
        m_items[to_upper_ascii(listed[i].dos_path)] = item;
    }
}

bool FolderDisk::LoadLayout(bool strict)
{
    std::string data;
    return MediaFile::ReadFile(GetLayoutPath().c_str(), k_media_file_no_limit, &data) && LoadLayoutData(data, strict);
}

bool FolderDisk::LoadLayoutData(const std::string& data, bool strict)
{
    if (data.size() < k_folder_disk_layout_header)
        return false;

    const u8* header = (const u8*)data.data();

    if ((read_u32_le(header) != k_folder_disk_layout_magic) || (read_u32_le(header + 4) != k_folder_disk_layout_version))
        return false;

    u32 blocks = read_u32_le(header + 8);
    mz_ulong raw_size = read_u32_le(header + 12);
    u32 packed_size = read_u32_le(header + 16);
    u64 session = read_u64_le(header + 20);
    u64 write = read_u64_le(header + 28);

    if (packed_size > data.size() - k_folder_disk_layout_header)
        return false;

    std::vector<u8> raw((size_t)raw_size);

    if ((mz_uncompress(raw.data(), &raw_size, header + k_folder_disk_layout_header, packed_size) != MZ_OK) ||
        (raw_size != raw.size()))
        return false;

    FatImage_Volume volume;
    volume.blocks = blocks;
    std::map<u32, FolderDisk_Rest> rest;
    bool metadata = true;
    size_t offset = 0;

    while (offset + 8 <= raw.size())
    {
        u32 lba = read_u32_le(raw.data() + offset);
        u32 count = read_u32_le(raw.data() + offset + 4);
        size_t size = (size_t)count * k_folder_disk_sector;
        offset += 8;

        if ((size > raw.size() - offset) || ((u64)lba + count > blocks))
            return false;

        if (count == 0)
            metadata = false;

        if (metadata)
        {
            FatImage_Run run = { lba, count, -1, (u64)volume.metadata.size() };
            volume.runs.push_back(run);
        }

        for (u32 i = 0; !metadata && (i < count); i++)
        {
            FolderDisk_Rest sector = { volume.metadata.size() + ((u64)i * k_folder_disk_sector), 0 };
            rest[lba + i] = sector;
        }

        volume.metadata.insert(volume.metadata.end(), raw.begin() + offset, raw.begin() + offset + size);
        offset += size;
    }

    FatImage::SortRuns(&volume.runs);
    FolderDiskView view(this, &volume, false);
    FatImage parser;

    if (!parser.Read(&view))
        return false;

    const std::vector<FatImage_File>& files = parser.GetFiles();

    if (strict && (files.size() + 1 != m_items.size()))
        return false;

    std::map<std::string, FolderDisk_Item> items = m_items;

    for (size_t i = 0; i < files.size(); i++)
    {
        std::map<std::string, FolderDisk_Item>::iterator found = items.find(files[i].path);
        bool known = (found != items.end()) && (found->second.directory == files[i].directory) &&
            (files[i].directory || (found->second.size == files[i].size));

        if (strict && !known)
            return false;

        if (found == items.end())
        {
            FolderDisk_Item item = FolderDisk_Item();

            if (!Route(files[i].path, &items, &item))
                continue;

            found = items.insert(std::make_pair(files[i].path, item)).first;
        }

        found->second.directory = files[i].directory;
        found->second.size = files[i].size;
        found->second.date = files[i].date;
        found->second.time = files[i].time;
        found->second.first_cluster = files[i].first_cluster;
    }

    std::vector<FatImage_Extent> extents;
    parser.GetSectorMap(&extents, true);
    int file = -1;
    u64 consumed = 0;

    for (size_t i = 0; i < extents.size(); i++)
    {
        const FatImage_Extent& extent = extents[i];

        if ((extent.file < 0) || files[extent.file].directory)
            continue;

        if (extent.file != file)
        {
            file = extent.file;
            consumed = 0;
        }

        std::map<std::string, FolderDisk_Item>::const_iterator found = items.find(files[extent.file].path);
        u32 count = extent.last - extent.first + 1;

        if ((found != items.end()) && (found->second.entry > 0))
        {
            FatImage_Run run = { extent.first, count, found->second.entry, consumed };
            volume.runs.push_back(run);
        }

        u64 length = files[extent.file].size;
        std::map<u32, FolderDisk_Rest>::iterator tail = length > consumed ?
            rest.find(extent.first + (u32)((length - consumed) / k_folder_disk_sector)) : rest.end();

        if ((tail != rest.end()) && (tail->first <= extent.last))
            tail->second.skip = (u32)(length % k_folder_disk_sector);

        consumed += (u64)count * k_folder_disk_sector;
    }

    FatImage::SortRuns(&volume.runs);
    m_volume = volume;
    m_rest = rest;
    m_items = items;
    m_end_session = session;
    m_end_write = write;
    return true;
}

bool FolderDisk::SaveLayout(const FatImage& disk, u64 session, u64 write)
{
    std::vector<FatImage_Extent> extents;
    std::vector<FatImage_Extent> kept;
    std::vector<FatImage_Extent> rest;
    std::vector<u8> raw;
    disk.GetSectorMap(&extents, true);

    if (session != 0)
        GetRest(disk, extents, m_resumed || ((session == m_end_session) && (write == m_end_write)), &rest);

    for (size_t i = 0; i < extents.size(); i++)
    {
        if ((extents[i].file < 0) || disk.GetFiles()[extents[i].file].directory)
            kept.push_back(extents[i]);
    }

    for (size_t i = 0; i < kept.size() + rest.size(); i++)
    {
        bool metadata = i < kept.size();
        const FatImage_Extent& extent = metadata ? kept[i] : rest[i - kept.size()];
        u32 count = extent.last - extent.first + 1;

        if (i == kept.size())
            raw.resize(raw.size() + 8, 0);

        size_t offset = raw.size();
        raw.resize(offset + 8 + ((size_t)count * k_folder_disk_sector));
        write_u32_le(raw.data() + offset, extent.first);
        write_u32_le(raw.data() + offset + 4, count);

        if (!ReadVolume(m_volume, extent.first, raw.data() + offset + 8, count, true) && metadata)
            return false;
    }

    mz_ulong packed_size = mz_compressBound((mz_ulong)raw.size());
    std::vector<u8> out(k_folder_disk_layout_header + packed_size);

    if (mz_compress2(out.data() + k_folder_disk_layout_header, &packed_size, raw.data(), (mz_ulong)raw.size(),
        MZ_DEFAULT_LEVEL) != MZ_OK)
        return false;

    write_u32_le(out.data(), k_folder_disk_layout_magic);
    write_u32_le(out.data() + 4, k_folder_disk_layout_version);
    write_u32_le(out.data() + 8, m_volume.blocks);
    write_u32_le(out.data() + 12, (u32)raw.size());
    write_u32_le(out.data() + 16, (u32)packed_size);
    write_u64_le(out.data() + 20, session);
    write_u64_le(out.data() + 28, write);
    out.resize(k_folder_disk_layout_header + packed_size);
    return MediaFile::WriteFileAtomic(GetLayoutPath().c_str(), out.data(), out.size());
}

void FolderDisk::GetRest(const FatImage& disk, const std::vector<FatImage_Extent>& extents, bool old,
    std::vector<FatImage_Extent>* rest)
{
    const std::vector<FatImage_File>& files = disk.GetFiles();
    std::vector<FatImage_Run> owners;
    u64 consumed = 0;

    for (size_t i = 0; i < extents.size(); i++)
    {
        u32 count = extents[i].last - extents[i].first + 1;

        if ((i == 0) || (extents[i].file != extents[i - 1].file))
            consumed = 0;

        FatImage_Run owner = { extents[i].first, count, extents[i].file, consumed };
        owners.push_back(owner);
        consumed += (u64)count * k_folder_disk_sector;
    }

    FatImage::SortRuns(&owners);
    std::map<u32, u32>::const_iterator slot = m_slots.begin();
    std::map<u32, FolderDisk_Rest>::const_iterator kept = old ? m_rest.begin() : m_rest.end();
    size_t next = 0;

    while ((slot != m_slots.end()) || (kept != m_rest.end()))
    {
        bool changed = (slot != m_slots.end()) && ((kept == m_rest.end()) || (slot->first <= kept->first));
        u32 lba = changed ? slot->first : kept->first;
        u32 skip = 0;

        if ((kept != m_rest.end()) && (kept->first == lba))
            ++kept;

        if (changed)
            ++slot;

        while ((next < owners.size()) && (owners[next].first + owners[next].count <= lba))
            next++;

        if ((next < owners.size()) && (owners[next].first <= lba))
        {
            const FatImage_Run& owner = owners[next];

            if ((owner.entry < 0) || files[owner.entry].directory)
                continue;

            u64 position = owner.offset + ((u64)(lba - owner.first) * k_folder_disk_sector);
            u64 size = files[owner.entry].size;

            if (position + k_folder_disk_sector <= size)
                continue;

            skip = position < size ? (u32)(size - position) : 0;
        }

        u8 sector[k_folder_disk_sector];
        ReadVolume(m_volume, lba, sector, 1, true);

        while ((skip < k_folder_disk_sector) && (sector[skip] == 0))
            skip++;

        if (skip == k_folder_disk_sector)
            continue;

        if (!rest->empty() && (rest->back().last + 1 == lba))
            rest->back().last++;
        else
        {
            FatImage_Extent extent = { lba, lba, -1 };
            rest->push_back(extent);
        }
    }
}

bool FolderDisk::SaveSession(u64 session, u64 write)
{
    u8 data[k_folder_disk_session_size];
    write_u64_le(data, session);
    write_u64_le(data + 8, write);
    return MediaFile::WriteFileAtomic(GetSessionPath().c_str(), data, sizeof(data));
}

void FolderDisk::LoadSession(u64* session, u64* write) const
{
    std::string data;
    bool valid = MediaFile::ReadFile(GetSessionPath().c_str(), k_folder_disk_session_size, &data, true) &&
        (data.size() == k_folder_disk_session_size);
    const u8* bytes = (const u8*)data.data();
    *session = valid ? read_u64_le(bytes) : 0;
    *write = valid ? read_u64_le(bytes + 8) : 0;
}

void FolderDisk::SetAside()
{
    std::string changes = GetChangesPath();
    SafeDelete(m_changes);
    m_slots.clear();
    MediaFile::RemoveFile((changes + ".refused").c_str());
    MediaFile::RenameFile(changes.c_str(), (changes + ".refused").c_str());
    MediaFile::RemoveFile(GetSessionPath().c_str());
    Log("The changes in %s can't be used, they're kept as %s.refused", m_data.c_str(), changes.c_str());
}

bool FolderDisk::LoadChanges()
{
    m_changes = MediaFile::OpenFile(GetChangesPath().c_str(), true);

    if (!IsValidPointer(m_changes))
        return false;

    s64 size = m_changes->GetSize();
    u32 slots = size > 0 ? (u32)(size / k_folder_disk_slot) : 0;
    u8 record[12];

    for (u32 slot = 0; slot < slots; slot++)
    {
        if (!m_changes->ReadAt((u64)slot * k_folder_disk_slot, record, sizeof(record)))
            return false;

        u32 lba = read_u32_le(record);

        if (lba == k_folder_disk_header)
            m_log_session = read_u64_le(record + 4);
        else if (lba < m_volume.blocks)
            m_slots[lba] = slot;
    }

    m_log_slots = slots;
    return true;
}

bool FolderDisk::WriteBack(u64 session, u64 write, FolderDisk_Result* result)
{
    *result = FolderDisk_Result();
    FolderDiskView view(this, &m_volume, true);
    FatImage parser;

    if (!parser.Read(&view))
    {
        result->refused = true;
        result->notes.push_back(std::string("The disk doesn't add up: ") + parser.GetReadError());
        return false;
    }

    const std::vector<FatImage_File>& files = parser.GetFiles();
    std::vector<FatImage_Extent> extents;
    parser.GetSectorMap(&extents, true);
    std::map<std::string, FolderDisk_Item> items = m_items;
    std::vector<std::vector<std::string> > deleted(m_layers.size());
    std::vector<bool> lists(m_layers.size(), false);
    std::set<std::string> present;
    std::vector<FolderDisk_Write> writes;
    size_t next = 0;

    for (size_t l = 0; l < m_layers.size(); l++)
        dos_fs_read_deleted(m_layers[l].folder, &deleted[l]);

    for (size_t i = 0; i < files.size(); i++)
    {
        const FatImage_File& file = files[i];
        present.insert(file.path);
        std::map<std::string, FolderDisk_Item>::iterator found = items.find(file.path);
        bool known = (found != items.end()) && (found->second.directory == file.directory);
        bool touched = IsTouched(extents, &next, (int)i);
        FolderDisk_Item item = known ? found->second : FolderDisk_Item();

        if (file.directory)
        {
            if (known)
                continue;

            if (!Route(file.path, &items, &item))
            {
                result->failed++;
                result->notes.push_back("No folder to write " + file.path + " to");
                continue;
            }

            item.directory = true;
            items[file.path] = item;

            if (MediaFile::MakeDirectories(path_join(m_layers[item.layer].folder, item.host).c_str()))
            {
                result->directories++;
                lists[item.layer] = unlist(&deleted[item.layer], item.host) || lists[item.layer];
            }
            else
            {
                result->failed++;
                result->notes.push_back("Unable to make " + path_join(m_layers[item.layer].folder, item.host));
            }

            continue;
        }

        if (known && !touched && (item.size == file.size) && (item.date == file.date) && (item.time == file.time) &&
            (item.first_cluster == file.first_cluster))
            continue;

        if (!known && !Route(file.path, &items, &item))
        {
            result->failed++;
            result->notes.push_back("No folder to write " + file.path + " to");
            continue;
        }

        FolderDisk_Write copy;
        copy.file = i;
        copy.item = item;
        copy.target = path_join(m_layers[item.layer].folder, item.host);
        writes.push_back(copy);
        std::string staging = copy.target + k_folder_disk_staging;
        bool dated = (item.date != file.date) || (item.time != file.time);

        if (!MediaFile::MakeDirectories(path_directory(copy.target).c_str()) || !parser.CopyOut(file, staging.c_str()))
        {
            result->failed++;
            result->notes.push_back("Unable to write " + copy.target);
        }
        else if (known && (item.entry > 0) && (item.size == file.size) && IsPresented(item.entry, staging) &&
            (!dated || (MediaFile::Exists(copy.target.c_str()) &&
            !same_path(m_tree->GetEntry((u32)item.entry).source, copy.target))))
        {
            MediaFile::RemoveFile(staging.c_str());
            writes.pop_back();
        }
    }

    m_tree->CloseSources();

    if (result->failed != 0)
    {
        for (size_t i = 0; i < writes.size(); i++)
            MediaFile::RemoveFile((writes[i].target + k_folder_disk_staging).c_str());

        return false;
    }

    for (size_t i = 0; i < writes.size(); i++)
    {
        const FatImage_File& file = files[writes[i].file];
        const FolderDisk_Item& item = writes[i].item;
        const std::string& target = writes[i].target;
        std::string temporary = target + k_folder_disk_staging;

        if (!SaveVersion(target))
        {
            MediaFile::RemoveFile(temporary.c_str());
            result->failed++;
            result->notes.push_back("Unable to keep the old " + target + " in the disk's history");
            continue;
        }

        if (!MediaFile::MoveIntoPlace(temporary.c_str(), target.c_str()))
        {
            MediaFile::RemoveFile(temporary.c_str());
            result->failed++;
            result->notes.push_back("Unable to write " + target);
            continue;
        }

        MediaFile::SetModified(target.c_str(), dos_time_to_host(file.date, file.time));
        result->written++;
        lists[item.layer] = unlist(&deleted[item.layer], item.host) || lists[item.layer];

        if ((item.entry > 0) && !m_tree->GetBase((u32)item.entry).empty())
        {
            const std::string& text = m_tree->GetBase((u32)item.entry);
            std::string base = path_join(path_join(m_layers[item.layer].folder, k_folder_disk_base), item.host);

            if (!MediaFile::MakeDirectories(path_directory(base).c_str()) ||
                !MediaFile::WriteFileAtomic(base.c_str(), text.data(), text.size()))
            {
                result->failed++;
                result->notes.push_back("Unable to write " + base);
            }
        }
    }

    if (result->failed != 0)
        return false;

    for (std::map<std::string, FolderDisk_Item>::reverse_iterator it = m_items.rbegin(); it != m_items.rend(); ++it)
    {
        const FolderDisk_Item& item = it->second;

        if (it->first.empty() || item.host.empty() || (present.count(it->first) != 0))
            continue;

        std::string target = path_join(m_layers[item.layer].folder, item.host);

        if (item.directory)
        {
            MediaFile::DeleteDirectory(target.c_str());
            result->directories++;
        }
        else if (!SaveVersion(target))
        {
            result->failed++;
            result->notes.push_back("Unable to keep the old " + target + " in the disk's history");
            continue;
        }
        else
        {
            MediaFile::RemoveFile(target.c_str());
            result->deleted++;
        }

        if (m_layers[item.layer].deletions)
        {
            unlist(&deleted[item.layer], item.host);
            deleted[item.layer].push_back(item.host);
            lists[item.layer] = true;
        }
    }

    for (size_t l = 0; l < m_layers.size(); l++)
    {
        if (lists[l] && !dos_fs_write_deleted(m_layers[l].folder, deleted[l]))
        {
            result->failed++;
            result->notes.push_back("Unable to write " + path_join(m_layers[l].folder, k_dos_deleted_list));
        }
    }

    if (result->failed != 0)
        return false;

    if (!SaveLayout(parser, m_rebased ? 0 : session, m_rebased ? 0 : write))
    {
        result->failed++;
        result->notes.push_back("Unable to write " + GetLayoutPath());
        return false;
    }

    result->done = true;
    return true;
}

bool FolderDisk::IsPresented(int entry, const std::string& path)
{
    u64 size = m_tree->GetEntry((u32)entry).size;
    MediaFile* file = MediaFile::OpenFile(path.c_str());
    std::vector<u8> written(64 * 1024);
    std::vector<u8> presented(written.size());
    bool same = IsValidPointer(file) && (file->GetSize() == (s64)size);

    for (u64 offset = 0; same && (offset < size); offset += written.size())
    {
        u32 count = (u32)MIN((u64)written.size(), size - offset);
        same = file->ReadAt(offset, written.data(), count) &&
            m_tree->ReadEntryAt((u32)entry, offset, presented.data(), count) &&
            (memcmp(written.data(), presented.data(), count) == 0);
    }

    SafeDelete(file);
    return same;
}

bool FolderDisk::Route(const std::string& path, std::map<std::string, FolderDisk_Item>* items, FolderDisk_Item* item)
    const
{
    size_t slash = path.find_last_of('\\');
    std::string parent = slash == std::string::npos ? std::string() : path.substr(0, slash);
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    std::map<std::string, FolderDisk_Item>::const_iterator found = items->find(parent);

    if (found == items->end())
        return false;

    *item = FolderDisk_Item();
    item->entry = -1;
    item->layer = found->second.layer;

    for (size_t l = 0; parent.empty() && (l < m_layers.size()); l++)
    {
        if (std::find(m_layers[l].names.begin(), m_layers[l].names.end(), name) != m_layers[l].names.end())
            item->layer = (u8)l;
    }

    item->host = found->second.children.empty() ? name : found->second.children + "/" + name;
    item->children = item->host;
    return item->layer < m_layers.size();
}

bool FolderDisk::IsTouched(const std::vector<FatImage_Extent>& extents, size_t* next, int file) const
{
    bool touched = false;

    while ((*next < extents.size()) && (extents[*next].file < file))
        (*next)++;

    for (; (*next < extents.size()) && (extents[*next].file == file); (*next)++)
    {
        std::map<u32, u32>::const_iterator it = m_slots.lower_bound(extents[*next].first);
        touched = touched || ((it != m_slots.end()) && (it->first <= extents[*next].last));
    }

    return touched;
}

std::string FolderDisk::GetChangesPath() const
{
    return path_join(path_join(m_data, k_folder_disk_folder), k_folder_disk_changes);
}

std::string FolderDisk::GetLayoutPath() const
{
    return path_join(path_join(m_data, k_folder_disk_folder), k_folder_disk_layout);
}

std::string FolderDisk::GetLockPath() const
{
    return path_join(path_join(m_data, k_folder_disk_folder), k_folder_disk_lock);
}

std::string FolderDisk::GetSessionPath() const
{
    return path_join(path_join(m_data, k_folder_disk_folder), k_folder_disk_session);
}

std::string FolderDisk::GetHistoryPath(const char* name) const
{
    std::string history = path_join(path_join(m_data, k_folder_disk_folder), k_folder_disk_history);
    return name[0] != 0 ? path_join(history, name) : history;
}

std::string FolderDisk::GetHistoryPath(u64 session, const char* extension) const
{
    return GetHistoryPath((session_name(session) + extension).c_str());
}
