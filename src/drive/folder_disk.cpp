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

#include <errno.h>
#include <stdarg.h>
#include <algorithm>
#include <chrono>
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
static const u32 k_folder_disk_point_magic = 0x50584447;
static const u32 k_folder_disk_point_header = 12;
static const u64 k_folder_disk_point_limit = 1024 * 1024 * 1024;
static const u64 k_folder_disk_carry_budget = 32 * 1024 * 1024;
static const u64 k_folder_disk_checkpoint_size = 8 * 1024 * 1024;
static const s64 k_folder_disk_time_slack = 2;
static const u32 k_folder_disk_max_blocks = (2048 * 1024) * 2;
static const char k_folder_disk_folder[] = "Disk";
static const char k_folder_disk_changes[] = "Changes";
static const char k_folder_disk_layout[] = "Layout";
static const char k_folder_disk_lock[] = "Lock";
static const char k_folder_disk_session[] = "Session";
static const char k_folder_disk_point[] = "Point";
static const char k_folder_disk_written[] = "Written";
static const char k_folder_disk_guarded[] = "Guarded";
static const char k_folder_disk_saves[] = "Saves";
static const char k_folder_disk_base[] = ".base";
#if defined(_WIN32)
static const char k_folder_disk_denied[] = "access denied, it may be read-only or in use";
#else
static const char k_folder_disk_denied[] = "access denied, it may be read-only";
#endif

enum FolderDisk_Content
{
    FOLDER_DISK_NONE = 0,
    FOLDER_DISK_GAME,
    FOLDER_DISK_DATA,
    FOLDER_DISK_TEMPORARY,
    FOLDER_DISK_MEMORY,
    FOLDER_DISK_CARRIED
};

struct FolderDisk_Record
{
    u32 parent;
    bool directory;
    u8 attributes;
    u8 layer;
    u16 date;
    u16 time;
    u64 size;
    u8 short_name[11];
    std::string name;
    std::string host;
    u8 content;
    std::string where;
    s64 modified;
    u32 blob;
    u32 base;
};

struct FolderDisk_Replacement
{
    std::string path;
    std::string staged;
    std::string backup;
    bool installed;
};

struct FolderDisk_Point
{
    u64 session;
    u64 write;
    u64 time;
    FolderDisk disk;
    std::string slots;
};

struct FolderDisk_Write
{
    size_t file;
    FolderDisk_Item item;
    std::string target;
    std::string staging;
};

static void put_u8(std::string* out, u8 value)
{
    out->push_back((char)value);
}

static void put_u16(std::string* out, u16 value)
{
    put_u8(out, (u8)value);
    put_u8(out, (u8)(value >> 8));
}

static void put_u32(std::string* out, u32 value)
{
    put_u16(out, (u16)value);
    put_u16(out, (u16)(value >> 16));
}

static void put_u64(std::string* out, u64 value)
{
    put_u32(out, (u32)value);
    put_u32(out, (u32)(value >> 32));
}

static void put_text(std::string* out, const std::string& text)
{
    put_u16(out, (u16)text.size());
    out->append(text);
}

static void put_data(std::string* out, const std::string& data)
{
    put_u32(out, (u32)data.size());
    out->append(data);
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
        return Data(U16());
    }

    std::string Data(size_t size)
    {
        if (!Has(size))
            return std::string();

        std::string data((const char*)m_data + m_offset, size);
        m_offset += size;
        return data;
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

static bool same_path(const std::string& a, const std::string& b)
{
#if defined(_WIN32)
    return strings_equal_ignore_case(path_forward_slashes(a), path_forward_slashes(b));
#else
    return a == b;
#endif
}

static bool relative_to(const std::string& path, const std::string& folder, std::string* rest)
{
    if (folder.empty() || (path.size() <= folder.size() + 1) || (path.compare(0, folder.size(), folder) != 0) ||
        ((path[folder.size()] != '/') && (path[folder.size()] != '\\')))
        return false;

    *rest = path_forward_slashes(path.substr(folder.size() + 1));
    return true;
}

static bool is_safe_name(const std::string& name)
{
    return !name.empty() && (name != ".") && (name != "..") && (name.find_first_of("/\\:") == std::string::npos);
}

static bool is_safe_relative(const std::string& path)
{
    std::vector<std::string> parts;
    split_string(path_forward_slashes(path), '/', &parts);

    if (is_absolute_path(path) || (path.find(':') != std::string::npos))
        return false;

    for (size_t i = 0; i < parts.size(); i++)
    {
        if (parts[i] == "..")
            return false;
    }

    return true;
}

static bool is_inflatable(u64 raw_size, u64 packed_size)
{
    return (raw_size <= (packed_size * 1032) + 1024) && (raw_size <= k_folder_disk_point_limit);
}

static bool close_times(s64 a, s64 b)
{
    return (a >= b - k_folder_disk_time_slack) && (a <= b + k_folder_disk_time_slack);
}

static bool has_path(u8 content)
{
    return (content == FOLDER_DISK_GAME) || (content == FOLDER_DISK_DATA) || (content == FOLDER_DISK_TEMPORARY);
}

static bool has_blob(u8 content)
{
    return (content == FOLDER_DISK_MEMORY) || (content == FOLDER_DISK_CARRIED);
}

static std::string parent_path(const std::string& path)
{
    size_t slash = path.find_last_of('\\');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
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

static bool newer_first(const std::pair<s64, size_t>& a, const std::pair<s64, size_t>& b)
{
    return a.first > b.first;
}

static u64 wall_time(void)
{
    return (u64)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

static std::string written_key(u8 kind, const std::string& rest)
{
    return std::string(kind == FOLDER_DISK_DATA ? "D" : "G") + rest;
}

static bool by_offset(const FatImage_Run& a, const FatImage_Run& b)
{
    return a.offset < b.offset;
}

static bool overlaps(const std::vector<FatImage_Extent>& extents, size_t begin, size_t end, const std::map<u32, u32>& sectors)
{
    for (size_t i = begin; i < end; i++)
    {
        std::map<u32, u32>::const_iterator it = sectors.lower_bound(extents[i].first);

        if ((it != sectors.end()) && (it->first <= extents[i].last))
            return true;
    }

    return false;
}

static bool same_chain(const std::vector<FatImage_Extent>& extents, size_t begin, size_t end,
    const std::vector<FatImage_Run>* runs)
{
    if (!IsValidPointer(runs))
        return begin == end;

    if (runs->size() != end - begin)
        return false;

    for (size_t i = begin; i < end; i++)
    {
        const FatImage_Run& run = (*runs)[i - begin];

        if ((run.first != extents[i].first) || (run.first + run.count != extents[i].last + 1))
            return false;
    }

    return true;
}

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

static void clear_file_error(void)
{
    errno = 0;
#if defined(_WIN32)
    SetLastError(0);
#endif
}

static std::string file_error_reason(void)
{
#if defined(_WIN32)
    DWORD error = GetLastError();

    if ((error == ERROR_SHARING_VIOLATION) || (error == ERROR_LOCK_VIOLATION))
        return "in use by another program";

    if (error == ERROR_ACCESS_DENIED)
        return k_folder_disk_denied;

    if ((error == ERROR_DISK_FULL) || (error == ERROR_HANDLE_DISK_FULL))
        return "the disk is full";

    if (error == ERROR_WRITE_PROTECT)
        return "the disk is write-protected";

    if (error == ERROR_DIR_NOT_EMPTY)
        return "it isn't empty";
#endif

    int code = errno;

    if (code == EBUSY)
        return "in use by another program";

#if defined(ETXTBSY)
    if (code == ETXTBSY)
        return "in use by another program";
#endif

    if ((code == EACCES) || (code == EPERM))
        return k_folder_disk_denied;

#if defined(EROFS)
    if (code == EROFS)
        return "the disk is read-only";
#endif

    if (code == ENOSPC)
        return "the disk is full";

#if defined(EDQUOT)
    if (code == EDQUOT)
        return "the disk is full";
#endif

#if defined(ENOTEMPTY)
    if (code == ENOTEMPTY)
        return "it isn't empty";
#endif

    return std::string();
}

static void add_file(FolderDisk_Result* result, const std::string& path, const char* outcome, const std::string& reason,
    bool failed)
{
    FolderDisk_File file;
    file.path = path;
    file.outcome = reason.empty() ? std::string(outcome) : std::string(outcome) + ": " + reason;
    file.failed = failed;
    result->files.push_back(file);

    if (failed)
        result->failed++;
}

static std::string count_files(u32 count, const char* what)
{
    return format_string("%u %s %s", count, count == 1 ? "file" : "files", what);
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
    m_end_session = 0;
    m_end_write = 0;
    m_locked = false;
    m_left = false;
    m_resumed = true;
    m_guarded = false;
    m_point = false;
    m_based = false;
    m_synced_known = false;
    m_stale = false;
    m_replaced = false;
    m_loaded_time = 0;
    m_volume.blocks = 0;
    m_recovery = FolderDisk_Result();
}

FolderDisk::~FolderDisk()
{
    Clear();
}

FolderDisk* FolderDisk::OpenSource(const char* source, const char* save_folder, const char* temp_folder,
    std::string* error, const char* key_text, bool write_saves, bool mark)
{
    std::string path = trim_trailing_separators(source);
    bool zip = ends_with_no_case(path.c_str(), ".zip");
    std::string name = path_strip_extension(path_filename(path), ".zip");
    std::string key = crc_key(IsValidPointer(key_text) ? std::string(key_text) : path + "|disk");
    std::string data = GetDataFolder(save_folder, name, key);
    std::string base = path;

    if (mark && (!MediaFile::MakeDirectories(data.c_str()) || !dos_fs_mark_save_folder(data)))
    {
        *error = "Unable to write to the disk's folder " + data;
        return NULL;
    }

    FolderDisk* disk = new FolderDisk();

    if (zip)
    {
        if (!IsValidPointer(temp_folder) || (temp_folder[0] == 0))
        {
            *error = "No temporary folder to unpack " + path;
            SafeDelete(disk);
            return NULL;
        }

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

    bool overlay = write_saves || zip || !IsWritable(path);
    std::string saves = overlay ? path_join(data, k_folder_disk_saves) : std::string();
    std::vector<FolderDisk_Layer> layers(1);
    layers[0].folder = overlay ? saves : path;
    layers[0].deletions = overlay;
    bool ok = true;

    if (HasSession(data))
    {
        FatImage* tree = build_folder_tree(base, saves, name);
        ok = IsValidPointer(tree) && disk->Recover(tree, layers, data, zip ? base : std::string(), path);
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
    return MediaFile::CanWriteToFolder(folder);
}

bool FolderDisk::HasSession(const std::string& data_folder)
{
    std::string path = path_join(path_join(data_folder, k_folder_disk_folder), k_folder_disk_changes);
    return MediaFile::Exists(path.c_str());
}

bool FolderDisk::DiscardSession(const std::string& data_folder)
{
    std::string folder = path_join(data_folder, k_folder_disk_folder);
    std::string lock = path_join(folder, k_folder_disk_lock);
    std::string changes = path_join(folder, k_folder_disk_changes);

    if (data_folder.empty() || !MediaFile::TakeLock(lock.c_str()))
        return false;

    MediaFile::RemoveFile(changes.c_str());
    bool ok = !MediaFile::Exists(changes.c_str());

    if (ok)
    {
        MediaFile::RemoveFile(path_join(folder, k_folder_disk_session).c_str());
        MediaFile::RemoveFile(path_join(folder, k_folder_disk_point).c_str());
        MediaFile::RemoveFile(path_join(folder, k_folder_disk_guarded).c_str());
        Log("The saves waiting in %s were discarded", folder.c_str());
    }

    MediaFile::ReleaseLock(lock.c_str());
    return ok;
}

bool FolderDisk::Recover(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
    const std::string& temporary, const std::string& path)
{
    Clear();
    m_tree = tree;
    m_layers = layers;
    m_data = data_folder;
    m_path = path;

    if (!TakeLock())
    {
        Fail("This disk is open in another Geardox: %s", GetDiskPath(k_folder_disk_lock).c_str());
        Clear();
        return false;
    }

    Log("The last session of %s wasn't written back, trying now", m_data.c_str());
    FolderDisk_Result recovery = FolderDisk_Result();
    recovery.path = m_path;
    recovery.data = m_data;
    u64 session = 0;
    u64 write = 0;
    std::string reason;
    LoadSession(&session, &write);
    LoadWritten();
    m_guarded = MediaFile::Exists(GetDiskPath(k_folder_disk_guarded).c_str());
    bool point = MediaFile::Exists(GetDiskPath(k_folder_disk_point).c_str());
    m_temporary = temporary;
    AddItems();
    bool ok = point ? LoadPointFile(&reason) : LoadLayout(false);

    if (ok)
    {
        FolderDiskView view(this, &m_volume, false);
        FatImage parser;
        m_synced_known = parser.Read(&view);

        for (size_t i = 0; m_synced_known && (i < parser.GetFiles().size()); i++)
        {
            const FatImage_File& file = parser.GetFiles()[i];
            FolderDisk_Item item = FolderDisk_Item();
            item.directory = file.directory;
            item.size = file.size;
            item.date = file.date;
            item.time = file.time;
            m_synced[file.path] = item;
        }
    }

    m_temporary.clear();

    if (!ok)
    {
        recovery.refused = true;
        recovery.notes.push_back(point ? reason : "The record of the game's drive can't be read");
    }
    else if (!LoadChanges())
    {
        ok = false;
        recovery.refused = true;
        recovery.notes.push_back("The waiting writes can't be read");
    }
    else
        ok = WriteBack(session, write, &recovery, NULL, NULL, NULL);

    SafeDelete(m_changes);

    if (ok)
        RemoveSession();
    else if (!recovery.refused)
    {
        std::string problem = recovery.notes.empty() ? std::string("they can't be written") : recovery.notes[0];

        for (size_t i = 0; i < recovery.files.size(); i++)
        {
            if (recovery.files[i].failed)
            {
                problem = DescribeFile(recovery.files[i]);
                break;
            }
        }

        if (m_replaced)
        {
            recovery.refused = true;
            recovery.notes.insert(recovery.notes.begin(), problem);
            recovery.notes.push_back("Other files of the same save were already written, so the rest can't be kept");
        }
        else
        {
            recovery.kept = true;
            Fail("Last time's saves are waiting: %s", problem.c_str());
        }
    }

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
        return Fail("This disk is open in another Geardox: %s", GetDiskPath(k_folder_disk_lock).c_str());

    LoadWritten();
    std::string point_path = GetDiskPath(k_folder_disk_point);
    AddItems();

    if (HasSession(m_data))
    {
        std::string reason;
        bool point = MediaFile::Exists(point_path.c_str());
        m_temporary = temporary;
        bool ok = point ? LoadPointFile(&reason) : LoadLayout(true);
        m_temporary.clear();

        if (ok && LoadChanges())
        {
            LoadSession(&m_end_session, &m_end_write);
            m_guarded = MediaFile::Exists(GetDiskPath(k_folder_disk_guarded).c_str());
            m_left = true;
            m_recovery.kept = true;
            Log("The last session's disk of %s is used as it was left", m_path.c_str());
            return true;
        }

        if (ok && point)
            return Fail("Unable to read %s", GetDiskPath(k_folder_disk_changes).c_str());

        if (point)
            Log("The last session's disk of %s can't be rebuilt: %s", m_path.c_str(), reason.c_str());

        if (!SetAside())
            return false;
    }

    RemoveSession();

    if (LoadLayout(true))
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
    std::string layout;

    if (!disk.Read(&view) || !MakeLayout(disk, 0, 0, NULL, &layout) || !SaveLayout(layout))
        return Fail("Unable to write %s", GetLayoutPath().c_str());

    return true;
}

void FolderDisk::SetTemporary(const std::string& folder)
{
    m_temporary = folder;
}

bool FolderDisk::NeedsCheckpoint() const
{
    return !m_guarded && ((u64)m_slots.size() * k_folder_disk_sector > k_folder_disk_checkpoint_size);
}

bool FolderDisk::Checkpoint(u64 session, u64 write, FolderDisk_Result* result)
{
    *result = FolderDisk_Result();
    result->path = m_path;

    if (!IsValidPointer(m_tree) || m_guarded)
        return false;

    if (m_slots.empty())
    {
        result->done = true;
        return true;
    }

    std::map<std::string, std::string> written;
    std::map<std::string, FolderDisk_Item> routed;
    std::set<std::string> held;
    std::string layout = m_layout;

    if (!WriteBack(session, write, result, &written, &routed, &held))
        return false;

    FolderDiskView view(this, &m_volume, true);
    FatImage parser;

    if (!parser.Read(&view) || !Rebuild(&parser, routed, written, held))
    {
        m_layout = layout;
        Log("The disk of %s was written back but can't follow its files, its changes stay", m_path.c_str());
        result->done = false;
        result->notes.push_back("The disk can't follow the files it wrote");
        return false;
    }

    parser.CloseRead();
    DropChanges();
    m_left = false;
    m_based = false;
    m_loaded.clear();
    m_fresh.clear();

    if (m_point)
    {
        std::string part;
        std::string reason;

        if (!MakePoint(session, write, 0, &part, &reason) ||
            !MediaFile::WriteFileAtomic(GetDiskPath(k_folder_disk_point).c_str(), part.data(), part.size()))
            Log("Unable to keep the disk of %s for a crash: %s", m_path.c_str(), reason.c_str());
    }

    Log("The disk of %s wrote back %u files while it runs", m_path.c_str(), result->written);
    return true;
}

bool FolderDisk::SavePoint(u64 session, u64 write, std::string* part, std::string* reason)
{
    return MakePoint(session, write, k_folder_disk_carry_budget, part, reason);
}

bool FolderDisk::FlushForRestore(u64 session, u64 write, std::string* reason)
{
    if (m_slots.empty())
        return true;

    FolderDisk_Result result;
    bool ok = m_guarded ? WriteBack(0, 0, &result, NULL, NULL, NULL) : Checkpoint(session, write, &result);

    if (ok)
        return true;

    *reason = result.notes.empty() ? "The game is writing to the disk, try again" : result.notes[0];

    for (size_t i = 0; i < result.files.size(); i++)
    {
        if (result.files[i].failed)
        {
            *reason = DescribeFile(result.files[i]);
            break;
        }
    }

    return false;
}

static bool stage_file(FolderDisk_Replacement& file, const std::string& path, const std::string& data)
{
    file.path = path;

    if (!MediaFile::CreateTemporary(path, &file.staged))
        return false;

    MediaFile* output = MediaFile::OpenFile(file.staged.c_str(), true);
    bool ok = IsValidPointer(output) && (data.empty() || output->WriteAt(0, data.data(), data.size())) && output->Flush();
    SafeDelete(output);
    return ok;
}

static bool install_file(FolderDisk_Replacement& file, MediaFile** current)
{
    if (MediaFile::Exists(file.path.c_str()))
    {
        std::string backup;

        if (MediaFile::IsDirectory(file.path.c_str()) || !MediaFile::CreateTemporary(file.path, &backup) ||
            !MediaFile::RemoveFile(backup.c_str()))
            return false;

        if (!MediaFile::RenameFile(file.path.c_str(), backup.c_str()))
        {
            if (!IsValidPointer(current) || !IsValidPointer(*current))
                return false;

            SafeDelete(*current);

            if (!MediaFile::RenameFile(file.path.c_str(), backup.c_str()))
                return false;
        }

        file.backup = backup;
    }

    file.installed = MediaFile::RenameFile(file.staged.c_str(), file.path.c_str());
    return file.installed;
}

static void finish_file(FolderDisk_Replacement& file, bool commit)
{
    if (!file.installed && !file.staged.empty())
        MediaFile::RemoveFile(file.staged.c_str());

    if (!commit && file.installed)
        MediaFile::RemoveFile(file.path.c_str());

    if (file.backup.empty())
        return;

    if (commit)
        MediaFile::RemoveFile(file.backup.c_str());
    else if (!MediaFile::RenameFile(file.backup.c_str(), file.path.c_str()))
        Error("Unable to restore %s, original retained at %s", file.path.c_str(), file.backup.c_str());
}

bool FolderDisk::LoadPoints(FolderDisk* const* disks, const std::string* parts, std::string* reason)
{
    FolderDisk_Point points[GDOX_MAX_HARD_DISKS];
    FolderDisk_Replacement files[GDOX_MAX_HARD_DISKS][2] = {};
    bool ok = true;

    for (int i = 0; ok && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        FolderDisk* disk = disks[i];

        if (!IsValidPointer(disk))
            continue;

        if (!disk->ReadPoint(parts[i], true, &points[i], reason))
        {
            ok = false;
            break;
        }

        if (!stage_file(files[i][0], disk->GetDiskPath(k_folder_disk_point), parts[i]) ||
            !stage_file(files[i][1], disk->GetDiskPath(k_folder_disk_changes), points[i].slots))
        {
            *reason = "Unable to stage the saved disk of " + disk->m_path;
            ok = false;
        }
    }

    for (int i = 0; ok && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        FolderDisk* disk = disks[i];

        if (!IsValidPointer(disk))
            continue;

        for (int j = 0; j < 2; j++)
        {
            FolderDisk_Replacement& file = files[i][j];
            bool installed = install_file(file, j == 1 ? &disk->m_changes : NULL);
            MediaFile* opened = installed ? MediaFile::OpenFile(file.path.c_str(), j == 1) : NULL;

            if (!IsValidPointer(opened))
            {
                *reason = "Unable to install " + file.path;
                ok = false;
                break;
            }

            if (j == 0)
            {
                SafeDelete(opened);
            }
            else
                points[i].disk.m_changes = opened;
        }
    }

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        FolderDisk* disk = disks[i];

        if (!IsValidPointer(disk))
            continue;

        if (ok)
            disk->CommitPoint(&points[i]);
        else
        {
            SafeDelete(points[i].disk.m_changes);
        }

        finish_file(files[i][1], ok);
        finish_file(files[i][0], ok);

        if (!ok && !disk->ReopenChanges())
            Error("Unable to reopen %s", disk->GetDiskPath(k_folder_disk_changes).c_str());
    }

    return ok;
}

void FolderDisk::CommitPoint(FolderDisk_Point* point)
{
    UsePoint(point);
    m_slots.swap(point->disk.m_slots);
    std::swap(m_changes, point->disk.m_changes);
    m_end_session = 0;
    m_end_write = 0;
    m_left = false;
    m_guarded = false;
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_guarded).c_str());
    FolderDiskView view(this, &m_volume, true);
    FatImage parser;
    m_loaded.clear();
    m_fresh.clear();
    m_loaded_time = point->time;
    m_based = parser.Read(&view);

    for (size_t i = 0; m_based && (i < parser.GetFiles().size()); i++)
    {
        const FatImage_File& file = parser.GetFiles()[i];
        FolderDisk_Item item = FolderDisk_Item();
        item.directory = file.directory;
        item.size = file.size;
        item.date = file.date;
        item.time = file.time;
        item.first_cluster = file.first_cluster;
        m_loaded[file.path] = item;
    }

    Log("The disk of %s is back as it was in the state, %u sectors pending", m_path.c_str(), (u32)m_slots.size());
}

void FolderDisk::SetGuarded()
{
    if (m_guarded)
        return;

    m_guarded = true;
    m_left = false;
    MediaFile::WriteFileAtomic(GetDiskPath(k_folder_disk_guarded).c_str(), "", 0);
    Log("A state of another moment of %s was loaded, its write-back keeps to the files DOS saves", m_path.c_str());
}

bool FolderDisk::IsGuarded() const
{
    return m_guarded;
}

bool FolderDisk::Close(u64 session, u64 write, bool resumed, FolderDisk_Result* result)
{
    *result = FolderDisk_Result();
    m_resumed = resumed;

    if (!IsValidPointer(m_tree))
        return true;

    if (!ReopenChanges())
    {
        result->path = m_path;
        result->data = m_data;
        result->kept = true;
        add_file(result, GetDiskPath(k_folder_disk_changes), "can't be reopened", file_error_reason(), true);
        Clear();
        return false;
    }

    bool changed = !m_slots.empty() || m_point;
    bool ok = true;

    if (changed)
        ok = WriteBack(session, write, result, NULL, NULL, NULL);
    else
    {
        FolderDiskView view(this, &m_volume, false);
        FatImage parser;
        std::string layout;
        result->data = m_data;
        result->done = true;
        clear_file_error();

        if ((session != m_end_session) || (write != m_end_write))
        {
            if (!parser.Read(&view))
                result->notes.push_back(std::string("DOS left the drive's files unfinished: ") + parser.GetReadError());
            else if (!MakeLayout(parser, session, write, NULL, &layout))
                add_file(result, GetLayoutPath(), "can't be made", std::string(), false);
            else if (!SaveLayout(layout))
                add_file(result, GetLayoutPath(), "can't be written", file_error_reason(), false);
        }

        if (!result->files.empty() || !result->notes.empty())
            Log("The layout of %s can't be kept: %s", m_path.c_str(), result->notes.empty() ?
                DescribeFile(result->files[0]).c_str() : result->notes[0].c_str());
    }

    result->path = m_path;

    if (ok)
    {
        SafeDelete(m_changes);
        RemoveSession();
    }
    else if (changed)
    {
        std::string part;
        std::string reason;
        std::string lost;
        std::string session_path = GetDiskPath(k_folder_disk_session);
        std::string changes_path = GetDiskPath(k_folder_disk_changes);
        std::string point_path = GetDiskPath(k_folder_disk_point);
        clear_file_error();

        if (!SaveSession(session, write))
            add_file(result, session_path, "can't be written", file_error_reason(), false);

        clear_file_error();

        if (!IsValidPointer(m_changes) && !MediaFile::WriteFileAtomic(changes_path.c_str(), "", 0))
        {
            reason = file_error_reason();
            add_file(result, changes_path, "can't be written", reason, false);
            lost = reason.empty() ? std::string("the save folder can't be written") : reason;
        }
        else if (!MediaFile::Exists(changes_path.c_str()))
            lost = "the waiting writes were removed from the save folder";

        if (!MakePoint(session, write, 0, &part, &reason))
        {
            add_file(result, point_path, "can't be made", reason, false);

            if (m_point && lost.empty())
                lost = reason;
        }
        else
        {
            clear_file_error();

            if (!MediaFile::WriteFileAtomic(point_path.c_str(), part.data(), part.size()))
            {
                reason = file_error_reason();
                add_file(result, point_path, "can't be written", reason, false);

                if (m_point && lost.empty())
                    lost = reason.empty() ? std::string("the save folder can't be written") : reason;
            }
        }

        if (lost.empty() && m_replaced)
            lost = "other files of the same save were already written";

        result->kept = lost.empty();

        if (result->kept)
            Log("The changes of %s stay in %s, the next launch tries again", m_path.c_str(), changes_path.c_str());
        else
        {
            result->notes.push_back("They can't be kept for the next time: " + lost);
            Log("The changes of %s can't be kept for the next launch: %s", m_path.c_str(), lost.c_str());
        }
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
        return "Last time's saves were written";

    if (recovery.refused)
        return recovery.kept ? "Last time's drive goes on as it was left" : "Last time's saves couldn't be written";

    return NULL;
}

void FolderDisk::Describe(const FolderDisk_Result& result, const std::string& name, std::string* title, std::string* detail)
{
    std::string problem = result.notes.empty() ? std::string() : result.notes[0];
    title->clear();
    detail->clear();

    for (size_t i = 0; i < result.files.size(); i++)
    {
        if (result.files[i].failed)
        {
            problem = DescribeFile(result.files[i]);
            break;
        }
    }

    if (result.done)
    {
        std::string counts = result.written > 0 ? count_files(result.written, "saved") : std::string();

        if (result.deleted > 0)
            counts += counts.empty() ? count_files(result.deleted, "deleted") :
                format_string(", %u deleted", result.deleted);

        if (!counts.empty())
            *title = name + ": " + counts;

        return;
    }

    if (!result.refused && (result.failed == 0))
        return;

    if (result.kept)
    {
        *title = name + ": saves are waiting";
        *detail = problem + (problem.empty() ? "" : "\n") +
            "Nothing was lost: Geardox tries again the next time the game opens.";
        return;
    }

    *title = name + ": some saves couldn't be written";
    *detail = problem;

    for (size_t i = 0; i < result.notes.size(); i++)
    {
        if (result.notes[i] != problem)
            *detail += (detail->empty() ? "" : "\n") + result.notes[i];
    }
}

std::string FolderDisk::DescribeFile(const FolderDisk_File& file)
{
    std::string name = path_filename(file.path);
    return (name.empty() ? file.path : name) + " " + file.outcome;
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

bool FolderDisk::ReopenChanges()
{
    if (IsValidPointer(m_changes) || m_slots.empty())
        return true;

    m_changes = MediaFile::OpenFile(GetDiskPath(k_folder_disk_changes).c_str(), true);
    return IsValidPointer(m_changes);
}

bool FolderDisk::Store(u32 lba, const u8* buffer)
{
    if (!ReopenChanges())
        return false;

    if (m_left)
        MediaFile::RemoveFile(GetDiskPath(k_folder_disk_session).c_str());

    m_left = false;

    if (m_based)
        m_fresh[lba] = 0;

    if (!IsValidPointer(m_changes))
    {
        m_changes = MediaFile::OpenNewFile(GetDiskPath(k_folder_disk_changes).c_str());

        if (!IsValidPointer(m_changes))
            return false;
    }

    std::map<u32, u32>::iterator found = m_slots.find(lba);

    if (found != m_slots.end())
        return m_changes->WriteAt(((u64)found->second * k_folder_disk_slot) + 4, buffer, k_folder_disk_sector);

    u32 slot = (u32)m_slots.size();
    u8 record[k_folder_disk_slot];
    write_u32_le(record, lba);
    memcpy(record + 4, buffer, k_folder_disk_sector);

    if (!m_changes->WriteAt((u64)slot * k_folder_disk_slot, record, sizeof(record)))
        return false;

    m_slots[lba] = slot;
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

    if (!ReopenChanges())
        return false;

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
    m_locked = MediaFile::TakeLock(GetDiskPath(k_folder_disk_lock).c_str());
    return m_locked;
}

void FolderDisk::ReleaseLock()
{
    if (m_locked)
        MediaFile::ReleaseLock(GetDiskPath(k_folder_disk_lock).c_str());

    m_locked = false;
}

void FolderDisk::Clear()
{
    SafeDelete(m_changes);
    m_slots.clear();
    m_rest.clear();
    ReleaseLock();
    SafeDelete(m_tree);

    if (!m_temporary.empty())
        MediaFile::RemoveTree(m_temporary.c_str());

    m_temporary.clear();
    m_layers.clear();
    m_data.clear();
    m_path.clear();
    m_volume = FatImage_Volume();
    m_volume.blocks = 0;
    m_layout.clear();
    m_items.clear();
    m_carried.clear();
    m_written.clear();
    m_loaded.clear();
    m_synced.clear();
    m_fresh.clear();
    m_loaded_time = 0;
    m_end_session = 0;
    m_end_write = 0;
    m_left = false;
    m_resumed = true;
    m_guarded = false;
    m_point = false;
    m_based = false;
    m_synced_known = false;
    m_stale = false;
    m_replaced = false;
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

    if ((packed_size > data.size() - k_folder_disk_layout_header) || !is_inflatable(raw_size, packed_size) ||
        (blocks == 0) || (blocks > k_folder_disk_max_blocks))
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
    m_layout = data;
    m_end_session = session;
    m_end_write = write;
    return true;
}

bool FolderDisk::MakeLayout(const FatImage& disk, u64 session, u64 write, const std::set<int>* freed, std::string* data)
{
    std::vector<FatImage_Extent> extents;
    std::vector<FatImage_Extent> kept;
    std::vector<FatImage_Extent> rest;
    std::vector<u8> raw;
    disk.GetSectorMap(&extents, true);

    if (session != 0)
        GetRest(disk, extents, m_resumed || ((session == m_end_session) && (write == m_end_write)), freed, &rest);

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
    data->resize(k_folder_disk_layout_header + packed_size);
    u8* out = (u8*)&(*data)[0];

    if (mz_compress2(out + k_folder_disk_layout_header, &packed_size, raw.data(), (mz_ulong)raw.size(),
        MZ_DEFAULT_LEVEL) != MZ_OK)
        return false;

    write_u32_le(out, k_folder_disk_layout_magic);
    write_u32_le(out + 4, k_folder_disk_layout_version);
    write_u32_le(out + 8, m_volume.blocks);
    write_u32_le(out + 12, (u32)raw.size());
    write_u32_le(out + 16, (u32)packed_size);
    write_u64_le(out + 20, m_stale ? 0 : session);
    write_u64_le(out + 28, m_stale ? 0 : write);
    data->resize(k_folder_disk_layout_header + packed_size);
    return true;
}

bool FolderDisk::SaveLayout(const std::string& data)
{
    if (!MediaFile::WriteFileAtomic(GetLayoutPath().c_str(), data.data(), data.size()))
        return false;

    m_layout = data;
    return true;
}

void FolderDisk::GetRest(const FatImage& disk, const std::vector<FatImage_Extent>& extents, bool old,
    const std::set<int>* freed, std::vector<FatImage_Extent>* rest)
{
    const std::vector<FatImage_File>& files = disk.GetFiles();
    std::vector<FatImage_Run> owners;
    std::vector<u32> lbas;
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

    for (std::map<u32, u32>::const_iterator it = m_slots.begin(); it != m_slots.end(); ++it)
        lbas.push_back(it->first);

    for (std::map<u32, FolderDisk_Rest>::const_iterator it = m_rest.begin(); old && (it != m_rest.end()); ++it)
        lbas.push_back(it->first);

    for (size_t i = 0; IsValidPointer(freed) && (i < m_volume.runs.size()); i++)
    {
        const FatImage_Run& run = m_volume.runs[i];

        for (u32 j = 0; (run.entry > 0) && (freed->count(run.entry) != 0) && (j < run.count); j++)
            lbas.push_back(run.first + j);
    }

    std::sort(lbas.begin(), lbas.end());
    lbas.erase(std::unique(lbas.begin(), lbas.end()), lbas.end());
    size_t next = 0;

    for (size_t i = 0; i < lbas.size(); i++)
    {
        u32 lba = lbas[i];
        u32 skip = 0;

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

bool FolderDisk::MakePoint(u64 session, u64 write, u64 budget, std::string* part, std::string* reason)
{
    std::vector<FatImage_Listed> listed;
    std::vector<std::pair<s64, size_t> > candidates;
    std::vector<bool> carry;
    std::map<std::string, u32> positions;
    std::vector<std::string> blobs;
    std::string records;
    std::string body;
    std::string rest;
    u64 archive_size = 0;
    s64 archive_modified = 0;
    u32 base = 0;
    u64 total = 0;
    part->clear();
    m_tree->ListEntries(&listed);
    carry.assign(listed.size(), false);

    if (!m_temporary.empty() && !MediaFile::GetFileInfo(m_path.c_str(), &archive_size, &archive_modified))
    {
        *reason = m_path + " can't be read";
        return false;
    }

    for (size_t i = 0; i < listed.size(); i++)
    {
        const FatImage_Entry& entry = m_tree->GetEntry(listed[i].index);
        u8 kind = entry.directory || (entry.memory >= 0) ? (u8)FOLDER_DISK_NONE : GetKind(entry.source, &rest);

        if ((kind == FOLDER_DISK_DATA) || ((kind == FOLDER_DISK_GAME) && (m_written.count(written_key(kind, rest)) != 0)))
            candidates.push_back(std::make_pair(entry.modified, i));
    }

    std::stable_sort(candidates.begin(), candidates.end(), newer_first);

    for (size_t i = 0; i < candidates.size(); i++)
    {
        u64 size = m_tree->GetEntry(listed[candidates[i].second].index).size;

        if (total + size > budget)
            continue;

        carry[candidates[i].second] = true;
        total += size;
    }

    for (size_t i = 0; i < listed.size(); i++)
    {
        u32 index = listed[i].index;
        const FatImage_Entry& entry = m_tree->GetEntry(index);
        std::string dos_path = to_upper_ascii(listed[i].dos_path);
        std::map<std::string, u32>::const_iterator parent = positions.find(parent_path(dos_path));
        std::string where;
        std::string data;
        u8 content = FOLDER_DISK_NONE;
        positions[dos_path] = (u32)i + 1;

        if (index == m_tree->GetBaseIndex())
            base = (u32)i + 1;

        if (entry.directory)
            content = FOLDER_DISK_NONE;
        else if (entry.memory >= 0)
            content = m_carried.count(dos_path) != 0 ? FOLDER_DISK_CARRIED : FOLDER_DISK_MEMORY;
        else if (!carry[i])
            content = GetKind(entry.source, &where);

        if (!entry.directory && (content == FOLDER_DISK_NONE))
            content = FOLDER_DISK_CARRIED;

        if (has_blob(content) && !m_tree->GetEntryData(index, &data))
        {
            *reason = entry.source + " can't be read";
            return false;
        }

        put_u32(&records, parent != positions.end() ? parent->second : 0);
        put_u8(&records, entry.directory ? 1 : 0);
        put_u8(&records, entry.attributes);
        put_u8(&records, entry.layer);
        put_u16(&records, entry.date);
        put_u16(&records, entry.time);
        put_u64(&records, entry.size);
        records.append((const char*)entry.short_name, sizeof(entry.short_name));
        put_text(&records, entry.name);
        put_text(&records, entry.host);
        put_u8(&records, content);

        if (has_path(content))
        {
            put_text(&records, where);
            put_u64(&records, (u64)entry.modified);
        }

        if (has_blob(content))
        {
            put_u32(&records, (u32)blobs.size());
            blobs.push_back(data);
        }

        const std::string& text = m_tree->GetBase(index);
        put_u32(&records, text.empty() ? 0 : (u32)blobs.size() + 1);

        if (!text.empty())
            blobs.push_back(text);
    }

    put_u64(&body, session);
    put_u64(&body, write);
    put_u64(&body, wall_time());
    put_u8(&body, m_temporary.empty() ? 0 : 1);
    put_u64(&body, archive_size);
    put_u64(&body, (u64)archive_modified);
    put_u32(&body, base);
    put_u8(&body, m_tree->GetEntry(0).layer);
    put_u32(&body, (u32)listed.size());
    body.append(records);
    put_data(&body, m_layout);
    put_u32(&body, (u32)m_slots.size());

    for (std::map<u32, u32>::const_iterator it = m_slots.begin(); it != m_slots.end(); ++it)
    {
        size_t offset = body.size();
        body.resize(offset + k_folder_disk_slot);
        write_u32_le((u8*)&body[offset], it->first);

        if (!IsValidPointer(m_changes) ||
            !m_changes->ReadAt(((u64)it->second * k_folder_disk_slot) + 4, &body[offset + 4], k_folder_disk_sector))
        {
            *reason = GetDiskPath(k_folder_disk_changes) + " can't be read";
            return false;
        }
    }

    put_u32(&body, (u32)blobs.size());

    for (size_t i = 0; i < blobs.size(); i++)
        put_data(&body, blobs[i]);

    if (body.size() > k_folder_disk_point_limit)
    {
        *reason = "its changes are too large to carry";
        return false;
    }

    mz_ulong packed_size = mz_compressBound((mz_ulong)body.size());
    part->resize(k_folder_disk_point_header + packed_size);
    u8* out = (u8*)&(*part)[0];

    if (mz_compress2(out + k_folder_disk_point_header, &packed_size, (const u8*)body.data(), (mz_ulong)body.size(),
        MZ_BEST_SPEED) != MZ_OK)
    {
        part->clear();
        *reason = "it can't be packed";
        return false;
    }

    write_u32_le(out, k_folder_disk_point_magic);
    write_u32_le(out + 4, (u32)body.size());
    write_u32_le(out + 8, (u32)packed_size);
    part->resize(k_folder_disk_point_header + packed_size);
    return true;
}

bool FolderDisk::ReadPoint(const std::string& part, bool state, FolderDisk_Point* point, std::string* reason)
{
    const u8* bytes = (const u8*)part.data();
    bool header = (part.size() >= k_folder_disk_point_header) && (read_u32_le(bytes) == k_folder_disk_point_magic);
    mz_ulong raw_size = header ? read_u32_le(bytes + 4) : 0;
    u32 packed_size = header ? read_u32_le(bytes + 8) : 0;
    std::vector<u8> body;
    const char* since = state ? " changed since this state was saved" : " changed since the game last ran";
    *reason = state ? "The state's disk can't be read" : "The record of the game's drive can't be read";

    if (!header || (packed_size > part.size() - k_folder_disk_point_header) || !is_inflatable(raw_size, packed_size))
        return false;

    body.resize((size_t)raw_size);

    if ((mz_uncompress(body.data(), &raw_size, bytes + k_folder_disk_point_header, packed_size) != MZ_OK) ||
        (raw_size != body.size()))
        return false;

    FolderDiskReader reader(body.data(), body.size());
    point->session = reader.U64();
    point->write = reader.U64();
    point->time = reader.U64();
    bool archive = reader.U8() != 0;
    u64 archive_size = reader.U64();
    s64 archive_modified = (s64)reader.U64();
    u32 base = reader.U32();
    u8 root_layer = reader.U8();
    u32 count = reader.U32();
    std::vector<FolderDisk_Record> records;
    std::vector<std::string> names(1);

    if (!reader.IsOk() || (count > body.size()) || (root_layer >= m_layers.size()) || (base > count))
        return false;

    for (u32 i = 0; i < count; i++)
    {
        FolderDisk_Record record;
        record.parent = reader.U32();
        record.directory = reader.U8() != 0;
        record.attributes = reader.U8();
        record.layer = reader.U8();
        record.date = reader.U16();
        record.time = reader.U16();
        record.size = reader.U64();
        reader.Bytes(record.short_name, sizeof(record.short_name));
        record.name = reader.Text();
        record.host = reader.Text();
        record.content = reader.U8();
        record.where = has_path(record.content) ? reader.Text() : std::string();
        record.modified = has_path(record.content) ? (s64)reader.U64() : 0;
        record.blob = has_blob(record.content) ? reader.U32() : 0;
        record.base = reader.U32();
        bool content = record.directory ? (record.content == FOLDER_DISK_NONE) :
            (has_blob(record.content) || (has_path(record.content) && is_safe_relative(record.where)));

        if (!reader.IsOk() || (record.parent > i) || ((record.parent > 0) && !records[record.parent - 1].directory) ||
            (record.layer >= m_layers.size()) || !is_safe_name(record.name) || !is_safe_relative(record.host) ||
            !content || (record.size > 0xFFFFFFFFULL))
            return false;

        names.push_back(dos_fs_join(names[record.parent], dos_fs_entry_name(record.short_name)));
        records.push_back(record);
    }

    std::string layout = reader.Data(reader.U32());
    u32 slots = reader.U32();

    if (!reader.IsOk() || (slots > body.size() / k_folder_disk_slot))
        return false;

    point->slots = reader.Data((size_t)slots * k_folder_disk_slot);
    u32 blob_count = reader.U32();
    std::vector<std::string> blobs;

    for (u32 i = 0; reader.IsOk() && (i < blob_count) && (i <= body.size()); i++)
        blobs.push_back(reader.Data(reader.U32()));

    if (!reader.IsOk() || (blobs.size() != blob_count))
        return false;

    std::vector<bool> used(blobs.size(), false);

    for (u32 i = 0; i < count; i++)
    {
        const FolderDisk_Record& record = records[i];

        if ((has_blob(record.content) && ((record.blob >= blobs.size()) || (blobs[record.blob].size() != record.size) ||
            used[record.blob])) || (record.base > blobs.size()) || ((record.base > 0) && used[record.base - 1]))
            return false;

        if (has_blob(record.content))
            used[record.blob] = true;

        if (record.base > 0)
            used[record.base - 1] = true;
    }

    std::set<std::string> checked;

    for (u32 i = 0; i < count; i++)
    {
        std::vector<std::string> parts;
        std::string prefix;
        split_string(path_forward_slashes(records[i].host), '/', &parts);

        for (size_t k = 0; k + (records[i].directory ? 0 : 1) < parts.size(); k++)
        {
            prefix = k == 0 ? parts[k] : prefix + "/" + parts[k];
            std::string folder = path_join(m_layers[records[i].layer].folder, prefix);

            if (checked.insert(folder).second && MediaFile::IsFolderLink(folder.c_str()))
                return false;
        }
    }

    u64 size = 0;
    s64 modified = 0;

    if (archive && (m_temporary.empty() || !MediaFile::GetFileInfo(m_path.c_str(), &size, &modified) ||
        (size != archive_size) || !close_times(modified, archive_modified)))
    {
        *reason = path_filename(m_path) + since;
        return false;
    }

    FatImage* tree = new FatImage();
    std::vector<u32> indices(1, 0);
    tree->SetRootLayer(root_layer);
    point->disk.m_tree = tree;
    point->disk.m_layers = m_layers;

    for (u32 i = 0; i < count; i++)
    {
        const FolderDisk_Record& record = records[i];
        FatImage_Entry entry = FatImage_Entry();
        entry.directory = record.directory;
        entry.attributes = record.attributes;
        entry.layer = record.layer;
        entry.date = record.date;
        entry.time = record.time;
        entry.size = record.size;
        memcpy(entry.short_name, record.short_name, sizeof(entry.short_name));
        entry.name = record.name;
        entry.host = record.host;
        entry.memory = -1;
        entry.base = -1;

        if (has_path(record.content))
        {
            entry.source = GetKindPath(record.content, record.where);
            bool found = MediaFile::GetFileInfo(entry.source.c_str(), &size, &modified);
            bool same = found && (size == record.size) &&
                ((record.content == FOLDER_DISK_TEMPORARY) || close_times(modified, record.modified));
            entry.modified = modified;

            if (!same)
            {
                *reason = names[i + 1] + (found ? std::string(since) : state ? std::string(" is missing") :
                    std::string(" was moved or deleted since the game last ran"));
                return false;
            }
        }

        if (record.content == FOLDER_DISK_CARRIED)
            point->disk.m_carried.insert(names[i + 1]);

        indices.push_back(tree->AddRecorded(indices[record.parent], entry,
            has_blob(record.content) ? &blobs[record.blob] : NULL, record.base > 0 ? &blobs[record.base - 1] : NULL));
    }

    tree->SetBaseIndex(base > 0 ? indices[base] : 0);
    point->disk.AddItems();

    if (!point->disk.LoadLayoutData(layout, true))
        return false;

    for (u32 i = 0; i < slots; i++)
    {
        u32 lba = read_u32_le((const u8*)point->slots.data() + ((size_t)i * k_folder_disk_slot));

        if (lba >= point->disk.m_volume.blocks)
            return false;

        if (state)
            point->disk.m_slots[lba] = i;
    }

    reason->clear();
    return true;
}

void FolderDisk::UsePoint(FolderDisk_Point* point)
{
    std::swap(m_tree, point->disk.m_tree);
    m_items.swap(point->disk.m_items);
    m_carried.swap(point->disk.m_carried);
    std::swap(m_volume, point->disk.m_volume);
    m_rest.swap(point->disk.m_rest);
    m_layout.swap(point->disk.m_layout);
    m_point = true;
    m_replaced = false;
}

bool FolderDisk::LoadPointFile(std::string* reason)
{
    std::string part;
    FolderDisk_Point point;

    if (!MediaFile::ReadFile(GetDiskPath(k_folder_disk_point).c_str(), k_media_file_no_limit, &part))
    {
        *reason = "The record of the game's drive can't be read";
        return false;
    }

    if (!ReadPoint(part, false, &point, reason))
        return false;

    UsePoint(&point);
    return true;
}

bool FolderDisk::Rebuild(FatImage* disk, const std::map<std::string, FolderDisk_Item>& items,
    const std::map<std::string, std::string>& written, const std::set<std::string>& held)
{
    const std::vector<FatImage_File>& files = disk->GetFiles();
    FolderDisk_Point point;
    FatImage* tree = new FatImage();
    std::map<std::string, u32> directories;
    std::string base_path;
    u32 base_index = 0;
    directories[""] = 0;
    tree->SetRootLayer(m_tree->GetEntry(0).layer);
    point.disk.m_tree = tree;
    point.disk.m_layers = m_layers;

    for (std::map<std::string, FolderDisk_Item>::const_iterator it = m_items.begin(); it != m_items.end(); ++it)
    {
        if ((it->second.entry > 0) && ((u32)it->second.entry == m_tree->GetBaseIndex()))
            base_path = it->first;
    }

    for (size_t i = 0; i < files.size(); i++)
    {
        const FatImage_File& file = files[i];
        std::string parent = parent_path(file.path);
        std::string name = parent.empty() ? file.path : file.path.substr(parent.size() + 1);
        std::map<std::string, u32>::const_iterator directory = directories.find(parent);
        std::map<std::string, FolderDisk_Item>::const_iterator old = m_items.find(file.path);
        std::map<std::string, FolderDisk_Item>::const_iterator item = items.find(file.path);
        std::map<std::string, std::string>::const_iterator target = written.find(file.path);
        bool known = (old != m_items.end()) && (old->second.entry > 0) && (old->second.directory == file.directory);
        FatImage_Entry entry = known ? m_tree->GetEntry((u32)old->second.entry) : FatImage_Entry();
        const std::string* base = known && !m_tree->GetBase((u32)old->second.entry).empty() ?
            &m_tree->GetBase((u32)old->second.entry) : NULL;
        std::string data;
        const std::string* content = NULL;
        u64 size = 0;

        if ((directory == directories.end()) || (item == items.end()) ||
            (!file.directory && !known && (target == written.end()) && (held.count(file.path) == 0)))
            return false;

        if (!known)
        {
            entry.name = name;
            make_short_name(name, entry.short_name);
            entry.host = item->second.host;
            entry.layer = item->second.layer;
            entry.memory = -1;
            entry.base = -1;
        }

        entry.directory = file.directory;
        entry.size = file.size;
        entry.date = file.date;
        entry.time = file.time;
        entry.attributes = file.attributes;
        entry.first_cluster = 0;

        if (target != written.end())
        {
            entry.source = target->second;
            MediaFile::GetFileInfo(entry.source.c_str(), &size, &entry.modified);
        }
        else if (held.count(file.path) != 0)
        {
            std::string staging;

            if (!MediaFile::CreateTemporary(GetDiskPath(k_folder_disk_point), &staging))
                return false;

            bool copied = disk->CopyOut(file, staging.c_str()) &&
                MediaFile::ReadFile(staging.c_str(), k_media_file_no_limit, &data, true);
            MediaFile::RemoveFile(staging.c_str());

            if (!copied)
                return false;

            content = &data;
            point.disk.m_carried.insert(file.path);
        }
        else if (known && (entry.memory >= 0))
        {
            if (!m_tree->GetEntryData((u32)old->second.entry, &data))
                return false;

            content = &data;

            if (m_carried.count(file.path) != 0)
                point.disk.m_carried.insert(file.path);
        }

        u32 index = tree->AddRecorded(directory->second, entry, content, base);

        if (file.directory)
            directories[file.path] = index;

        if (file.path == base_path)
            base_index = index;
    }

    tree->SetBaseIndex(base_index);
    point.disk.AddItems();

    if (!point.disk.LoadLayoutData(m_layout, true))
        return false;

    m_tree->CloseSources();
    std::swap(m_tree, point.disk.m_tree);
    m_items.swap(point.disk.m_items);
    m_carried.swap(point.disk.m_carried);
    std::swap(m_volume, point.disk.m_volume);
    m_rest.swap(point.disk.m_rest);
    m_end_session = point.disk.m_end_session;
    m_end_write = point.disk.m_end_write;
    m_replaced = false;
    return true;
}

void FolderDisk::LoadWritten()
{
    std::vector<std::string> lines;
    dos_fs_read_list(GetDiskPath(k_folder_disk_written), &lines);
    for (size_t i = 0; i < lines.size(); i++)
    {
        size_t space = lines[i].find(' ');

        if (space != std::string::npos)
            m_written[lines[i].substr(space + 1)] = strtoull(lines[i].substr(0, space).c_str(), NULL, 10);
    }
}

bool FolderDisk::SaveSession(u64 session, u64 write)
{
    u8 data[k_folder_disk_session_size];
    write_u64_le(data, session);
    write_u64_le(data + 8, write);
    return MediaFile::WriteFileAtomic(GetDiskPath(k_folder_disk_session).c_str(), data, sizeof(data));
}

void FolderDisk::LoadSession(u64* session, u64* write) const
{
    std::string data;
    bool valid = MediaFile::ReadFile(GetDiskPath(k_folder_disk_session).c_str(), k_folder_disk_session_size, &data,
        true) && (data.size() == k_folder_disk_session_size);
    const u8* bytes = (const u8*)data.data();
    *session = valid ? read_u64_le(bytes) : 0;
    *write = valid ? read_u64_le(bytes + 8) : 0;
}

void FolderDisk::RemoveSession()
{
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_changes).c_str());
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_session).c_str());
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_point).c_str());
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_guarded).c_str());
}

bool FolderDisk::SetAside()
{
    SafeDelete(m_changes);
    m_slots.clear();
    std::string paths[] = { GetDiskPath(k_folder_disk_point), GetDiskPath(k_folder_disk_session),
        GetDiskPath(k_folder_disk_guarded), GetDiskPath(k_folder_disk_changes) };
    std::string suffix = ".refused";
    int number = 0;

    for (int i = 0; i < 4; )
    {
        if (MediaFile::Exists((paths[i] + suffix).c_str()))
        {
            suffix = format_string(".refused.%d", ++number);
            i = 0;
        }
        else
            i++;
    }

    std::vector<std::string> copies;
    int i = 0;

    for (; i < 3; i++)
    {
        if (!MediaFile::Exists(paths[i].c_str()))
            continue;

        std::string data;
        std::string copy = paths[i] + suffix;

        if (!MediaFile::ReadFile(paths[i].c_str(), k_folder_disk_point_limit, &data, true) ||
            !MediaFile::WriteFileAtomic(copy.c_str(), data.data(), data.size()))
            break;

        copies.push_back(copy);
    }

    std::string refused = paths[3] + suffix;

    if ((i < 3) || !MediaFile::RenameFile(paths[3].c_str(), refused.c_str()))
    {
        for (size_t j = 0; j < copies.size(); j++)
            MediaFile::RemoveFile(copies[j].c_str());

        return Fail("Unable to set aside %s", paths[i].c_str());
    }

    Log("The changes in %s can't be used, they're kept as %s", m_data.c_str(), refused.c_str());
    return true;
}

bool FolderDisk::LoadChanges()
{
    m_changes = MediaFile::OpenFile(GetDiskPath(k_folder_disk_changes).c_str(), true);

    if (!IsValidPointer(m_changes))
        return false;

    s64 size = m_changes->GetSize();
    u32 slots = size > 0 ? (u32)(size / k_folder_disk_slot) : 0;
    u8 record[4];

    for (u32 slot = 0; slot < slots; slot++)
    {
        if (!m_changes->ReadAt((u64)slot * k_folder_disk_slot, record, sizeof(record)))
            return false;

        u32 lba = read_u32_le(record);

        if (lba < m_volume.blocks)
            m_slots[lba] = slot;
    }

    return true;
}

void FolderDisk::DropChanges()
{
    SafeDelete(m_changes);
    m_slots.clear();
    MediaFile::RemoveFile(GetDiskPath(k_folder_disk_changes).c_str());
}

bool FolderDisk::WriteBack(u64 session, u64 write, FolderDisk_Result* result,
    std::map<std::string, std::string>* written, std::map<std::string, FolderDisk_Item>* routed,
    std::set<std::string>* held)
{
    *result = FolderDisk_Result();
    result->path = m_path;
    result->data = m_data;
    FolderDiskView view(this, &m_volume, true);
    FatImage parser;

    if (!parser.Read(&view))
    {
        result->refused = true;
        result->notes.push_back(std::string("DOS left the drive's files unfinished: ") + parser.GetReadError());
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
    std::vector<FolderDisk_Item> removals;
    std::set<int> freed;
    std::map<int, std::vector<FatImage_Run> > chains;
    std::string layout;
    bool listed = false;
    u64 now = wall_time();
    size_t next = 0;

    for (size_t l = 0; l < m_layers.size(); l++)
        dos_fs_read_deleted(m_layers[l].folder, &deleted[l]);

    for (size_t i = 0; i < m_volume.runs.size(); i++)
    {
        if (m_volume.runs[i].entry > 0)
            chains[m_volume.runs[i].entry].push_back(m_volume.runs[i]);
    }

    for (std::map<int, std::vector<FatImage_Run> >::iterator it = chains.begin(); it != chains.end(); ++it)
        std::sort(it->second.begin(), it->second.end(), by_offset);

    for (size_t i = 0; i < files.size(); i++)
    {
        const FatImage_File& file = files[i];
        present.insert(file.path);
        std::map<std::string, FolderDisk_Item>::iterator found = items.find(file.path);
        bool known = (found != items.end()) && (found->second.directory == file.directory);
        FolderDisk_Item item = known ? found->second : FolderDisk_Item();

        while ((next < extents.size()) && (extents[next].file < (int)i))
            next++;

        size_t begin = next;

        while ((next < extents.size()) && (extents[next].file == (int)i))
            next++;

        std::map<int, std::vector<FatImage_Run> >::const_iterator chain = chains.find(item.entry);
        bool touched = overlaps(extents, begin, next, m_slots) || (known && (item.entry > 0) &&
            !same_chain(extents, begin, next, chain != chains.end() ? &chain->second : NULL));

        if (file.directory)
        {
            if (known)
                continue;

            if (!Route(file.path, &items, &item))
            {
                add_file(result, file.path, "has no folder to go to", std::string(), true);
                continue;
            }

            item.directory = true;
            items[file.path] = item;
            std::string folder = path_join(m_layers[item.layer].folder, item.host);
            clear_file_error();

            if (MediaFile::MakeDirectories(folder.c_str()))
            {
                result->directories++;
                add_file(result, folder, "folder made", std::string(), false);
                lists[item.layer] = unlist(&deleted[item.layer], item.host) || lists[item.layer];
            }
            else
                add_file(result, folder, "folder can't be made", file_error_reason(), true);

            continue;
        }

        bool same = known && (item.size == file.size) && (item.date == file.date) && (item.time == file.time) &&
            (item.first_cluster == file.first_cluster);
        bool carried = known && (item.entry > 0) && (m_tree->GetEntry((u32)item.entry).memory >= 0) &&
            (m_carried.count(file.path) != 0);
        bool missing = same && !touched && !m_guarded && carried &&
            !MediaFile::Exists(path_join(m_layers[item.layer].folder, item.host).c_str());

        if (same && (!touched || m_guarded) && !missing && (!m_based || !carried))
            continue;

        if (!known && !Route(file.path, &items, &item))
        {
            add_file(result, file.path, "has no folder to go to", std::string(), true);
            continue;
        }

        std::map<std::string, FolderDisk_Item>::const_iterator loaded = m_loaded.find(file.path);
        std::string target = path_join(m_layers[item.layer].folder, item.host);

        if (m_based && (loaded != m_loaded.end()) && !loaded->second.directory && (loaded->second.size == file.size) &&
            (loaded->second.date == file.date) && (loaded->second.time == file.time) &&
            (loaded->second.first_cluster == file.first_cluster) && !overlaps(extents, begin, next, m_fresh) &&
            MediaFile::Exists(target.c_str()))
        {
            std::string rest;
            u8 kind = GetKind(target, &rest);
            std::map<std::string, u64>::const_iterator when = m_written.find(written_key(kind, rest));
            std::string data;
            std::string host;
            items[file.path] = item;

            if ((when != m_written.end()) && (when->second > m_loaded_time))
            {
                m_stale = true;

                if (IsValidPointer(held) && (!same || touched))
                    held->insert(file.path);

                continue;
            }

            if (same && !touched && m_tree->GetEntryData((u32)item.entry, &data) &&
                MediaFile::ReadFile(target.c_str(), k_media_file_no_limit, &host, true) && (host == data))
                continue;

            missing = true;
        }

        items[file.path] = item;
        FolderDisk_Write copy;
        copy.file = i;
        copy.item = item;
        copy.target = target;
        std::string& staging = copy.staging;
        bool dated = (item.date != file.date) || (item.time != file.time);
        clear_file_error();

        if (!MediaFile::MakeDirectories(path_directory(copy.target).c_str()) ||
            !MediaFile::CreateTemporary(copy.target, &staging) || !parser.CopyOut(file, staging.c_str()))
        {
            add_file(result, copy.target, "can't be written", file_error_reason(), true);
            if (!staging.empty())
                MediaFile::RemoveFile(staging.c_str());
        }
        else if (!missing && known && (item.entry > 0) && (item.size == file.size) && IsPresented(item.entry, staging) &&
            (!dated || (MediaFile::Exists(copy.target.c_str()) &&
            !same_path(m_tree->GetEntry((u32)item.entry).source, copy.target))))
            MediaFile::RemoveFile(staging.c_str());
        else
            writes.push_back(copy);
    }

    std::set<std::string> kept;

    for (std::map<std::string, FolderDisk_Item>::reverse_iterator it = m_items.rbegin(); !m_guarded &&
        (it != m_items.rend()); ++it)
    {
        if (it->first.empty() || it->second.host.empty() || (present.count(it->first) != 0) ||
            (m_based && (m_loaded.count(it->first) == 0)))
            continue;

        if (!m_synced_known || IsSynced(it->first, it->second, kept))
            removals.push_back(it->second);
        else
        {
            for (std::string parent = parent_path(it->first); !parent.empty(); parent = parent_path(parent))
                kept.insert(parent);
        }
    }

    m_tree->CloseSources();

    for (size_t i = 0; i < writes.size(); i++)
    {
        if (writes[i].item.entry > 0)
            freed.insert(writes[i].item.entry);
    }

    for (size_t i = 0; i < removals.size(); i++)
    {
        if (removals[i].entry > 0)
            freed.insert(removals[i].entry);
    }

    if ((result->failed == 0) && !m_guarded && !MakeLayout(parser, session, write, &freed, &layout))
        add_file(result, GetLayoutPath(), "can't be made", std::string(), true);

    if (result->failed != 0)
    {
        for (size_t i = 0; i < writes.size(); i++)
        {
            MediaFile::RemoveFile(writes[i].staging.c_str());
            add_file(result, writes[i].target, "not written, the save stopped", std::string(), true);
        }

        return false;
    }

    m_tree->CloseSources();

    for (size_t i = 0; i < writes.size(); i++)
    {
        const FatImage_File& file = files[writes[i].file];
        const FolderDisk_Item& item = writes[i].item;
        const std::string& target = writes[i].target;
        const std::string& temporary = writes[i].staging;
        std::string rest;
        clear_file_error();

        if (!MediaFile::MoveIntoPlace(temporary.c_str(), target.c_str()))
        {
            add_file(result, target, "can't be written", file_error_reason(), true);
            MediaFile::RemoveFile(temporary.c_str());
            continue;
        }

        if ((item.entry > 0) && same_path(m_tree->GetEntry((u32)item.entry).source, target))
            m_replaced = true;

        clear_file_error();

        if (MediaFile::SetModified(target.c_str(), dos_time_to_host(file.date, file.time)))
            add_file(result, target, "saved", std::string(), false);
        else
            add_file(result, target, "saved, but its date can't be set", file_error_reason(), false);

        result->written++;
        lists[item.layer] = unlist(&deleted[item.layer], item.host) || lists[item.layer];

        if (IsValidPointer(written))
            (*written)[file.path] = target;

        u8 kind = GetKind(target, &rest);

        if ((kind == FOLDER_DISK_GAME) || (kind == FOLDER_DISK_DATA))
        {
            m_written[written_key(kind, rest)] = now;
            listed = true;
        }

        if ((item.entry > 0) && !m_tree->GetBase((u32)item.entry).empty())
        {
            const std::string& text = m_tree->GetBase((u32)item.entry);
            std::string base = path_join(path_join(m_layers[item.layer].folder, k_folder_disk_base), item.host);
            clear_file_error();

            if (!MediaFile::MakeDirectories(path_directory(base).c_str()) ||
                !MediaFile::WriteFileAtomic(base.c_str(), text.data(), text.size()))
                add_file(result, base, "can't be written", file_error_reason(), true);
        }
    }

    std::vector<std::string> lines;

    for (std::map<std::string, u64>::const_iterator it = m_written.begin(); listed && (it != m_written.end()); ++it)
        lines.push_back(format_string("%llu ", (unsigned long long)it->second) + it->first);

    if (listed && !dos_fs_write_list(GetDiskPath(k_folder_disk_written), lines))
        Log("Unable to write %s, states won't carry the files written to %s", GetDiskPath(k_folder_disk_written).c_str(),
            m_path.c_str());

    if (result->failed != 0)
        return false;

    for (size_t i = 0; i < removals.size(); i++)
    {
        const FolderDisk_Item& item = removals[i];
        std::string target = path_join(m_layers[item.layer].folder, item.host);
        clear_file_error();
        bool removed = item.directory ? MediaFile::DeleteDirectory(target.c_str()) :
            MediaFile::RemoveFile(target.c_str());
        std::string reason = removed ? std::string() : file_error_reason();

        if (!removed && !item.directory && MediaFile::Exists(target.c_str()))
        {
            add_file(result, target, "can't be deleted", reason, true);
            continue;
        }

        if (!removed && item.directory && MediaFile::IsDirectory(target.c_str()))
            add_file(result, target, "folder kept", reason, false);
        else
        {
            if (item.directory)
                result->directories++;
            else
                result->deleted++;

            add_file(result, target, item.directory ? "folder deleted" : "deleted", std::string(), false);

            if ((item.entry > 0) && same_path(m_tree->GetEntry((u32)item.entry).source, target))
                m_replaced = true;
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
        clear_file_error();

        if (lists[l] && !dos_fs_write_deleted(m_layers[l].folder, deleted[l]))
            add_file(result, path_join(m_layers[l].folder, k_dos_deleted_list), "can't be written", file_error_reason(),
                true);
    }

    if (result->failed != 0)
        return false;

    clear_file_error();

    if (m_guarded)
        MediaFile::RemoveFile(GetLayoutPath().c_str());
    else if (!SaveLayout(layout))
    {
        add_file(result, GetLayoutPath(), "can't be written", file_error_reason(), true);
        return false;
    }

    if (IsValidPointer(routed))
        *routed = items;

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

bool FolderDisk::IsSynced(const std::string& path, const FolderDisk_Item& item, const std::set<std::string>& kept) const
{
    std::map<std::string, FolderDisk_Item>::const_iterator synced = m_synced.find(path);

    if ((synced == m_synced.end()) || (kept.count(path) != 0) || (synced->second.directory != item.directory))
        return false;

    std::string host = path_join(m_layers[item.layer].folder, item.host);

    if (!MediaFile::Exists(host.c_str()))
        return true;

    if (MediaFile::IsDirectory(host.c_str()) != synced->second.directory)
        return false;

    if (synced->second.directory)
        return true;

    u64 size = 0;
    s64 modified = 0;
    u16 date = 0;
    u16 time_value = 0;

    if (!MediaFile::GetFileInfo(host.c_str(), &size, &modified))
        return false;

    host_time_to_dos(modified, &date, &time_value);
    return (size == synced->second.size) && (date == synced->second.date) && (time_value == synced->second.time);
}

bool FolderDisk::Route(const std::string& path, std::map<std::string, FolderDisk_Item>* items, FolderDisk_Item* item)
    const
{
    std::string parent = parent_path(path);
    std::string name = parent.empty() ? path : path.substr(parent.size() + 1);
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

u8 FolderDisk::GetKind(const std::string& path, std::string* rest) const
{
    if (relative_to(path, m_temporary, rest))
        return FOLDER_DISK_TEMPORARY;

    if (relative_to(path, m_data, rest))
        return FOLDER_DISK_DATA;

    if (relative_to(path, m_path, rest))
        return FOLDER_DISK_GAME;

    return FOLDER_DISK_NONE;
}

std::string FolderDisk::GetKindPath(u8 kind, const std::string& rest) const
{
    const std::string& root = kind == FOLDER_DISK_DATA ? m_data : (kind == FOLDER_DISK_TEMPORARY ? m_temporary : m_path);
    return path_join(root, rest);
}

std::string FolderDisk::GetLayoutPath() const
{
    return GetDiskPath(k_folder_disk_layout);
}

std::string FolderDisk::GetDiskPath(const char* name) const
{
    return path_join(path_join(m_data, k_folder_disk_folder), name);
}
