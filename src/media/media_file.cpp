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

#include <chrono>
#include "media_file.h"
#include "media_file_native.h"
#include "../common/common.h"
#include "../common/process_utils.h"

#if defined(__LIBRETRO__)
#include "media_file_libretro.h"
#include "../cdrom/cdrom_common.h"
#endif

MediaFile::~MediaFile()
{

}

MediaFile* MediaFile::OpenFile(const char* path, bool writable, bool frequent_access)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
    {
        MediaFile* file = new MediaFileLibretro(frequent_access);
        if (file->Open(path, writable))
            return file;

        SafeDelete(file);
        return NULL;
    }

    if (IsCdRomUri(path))
        return NULL;
#else
    UNUSED(frequent_access);
#endif

    MediaFile* file = new MediaFileNative;
    if (file->Open(path, writable))
        return file;

    SafeDelete(file);
    return NULL;
}

MediaFile* MediaFile::OpenNewFile(const char* path, bool sparse)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
    {
        MediaFile* file = new MediaFileLibretro;

        if (file->Create(path))
            return file;

        SafeDelete(file);
        return NULL;
    }
#endif

    MediaFile* file = new MediaFileNative;

    if (file->Create(path))
    {
        if (sparse)
            set_file_sparse(path);

        return file;
    }

    SafeDelete(file);
    return NULL;
}

bool MediaFile::ListDirectory(const char* path, std::vector<std::string>& folders, std::vector<std::string>& files)
{
    folders.clear();
    files.clear();

    if (!IsValidPointer(path) || (path[0] == '\0'))
        return false;

#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::HasVfsDirectories() && MediaFileLibretro::ListDirectory(path, folders, files);
#endif

    return MediaFileNative::ListDirectory(path, folders, files);
}

bool MediaFile::FindPathIgnoringCase(const std::string& directory, const std::string& relative, std::string* found)
{
    *found = directory;
    size_t start = 0;

    while (start < relative.size())
    {
        size_t end = relative.find('/', start);

        if (end == std::string::npos)
            end = relative.size();

        std::string part = relative.substr(start, end - start);
        bool last = end == relative.size();
        start = end + 1;

        if (part.empty() || (part == "."))
            continue;

        if (part == "..")
        {
            *found += "/..";
            continue;
        }

        std::vector<std::string> folders;
        std::vector<std::string> files;

        if (!ListDirectory(found->c_str(), folders, files))
            return false;

        int i = last ? find_no_case(files, part) : -1;

        if (i >= 0)
        {
            *found += "/" + files[i];
            continue;
        }

        i = find_no_case(folders, part);

        if (i < 0)
            return false;

        *found += "/" + folders[i];
    }

    return true;
}

bool MediaFile::GetFileInfo(const char* path, u64* size, s64* modified)
{
    if (!IsValidPointer(path) || (path[0] == '\0'))
        return false;

#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
    {
        bool found = false;

        if (MediaFileLibretro::GetFileInfo(path, &found, size, modified))
            return found;

        MediaFile* file = OpenFile(path);

        if (!IsValidPointer(file))
            return false;

        *size = (u64)file->GetSize();
        *modified = 0;
        SafeDelete(file);
        return true;
    }
#endif

    return MediaFileNative::GetFileInfo(path, size, modified);
}

bool MediaFile::Exists(const char* path)
{
    if (!IsValidPointer(path) || (path[0] == '\0'))
        return false;

#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::Exists(path);
#endif

    return MediaFileNative::Exists(path);
}

bool MediaFile::IsDirectory(const char* path)
{
    if (!IsValidPointer(path) || (path[0] == '\0'))
        return false;

#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::IsDirectory(path);
#endif

    return MediaFileNative::IsDirectory(path);
}

bool MediaFile::IsFolderLink(const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return false;
#endif

    return IsValidPointer(path) && MediaFileNative::IsFolderLink(path);
}

static MediaFile* open_whole_file(const char* path, u64 max_size, bool allow_empty, u64* size)
{
    MediaFile* file = MediaFile::OpenFile(path);

    if (!IsValidPointer(file))
        return NULL;

    s64 file_size = file->GetSize();

    if ((file_size < 0) || ((u64)file_size > max_size) || ((u64)file_size > (u64)SIZE_MAX) ||
        ((file_size == 0) && !allow_empty))
    {
        SafeDelete(file);
        return NULL;
    }

    *size = (u64)file_size;
    return file;
}

bool MediaFile::ReadFile(const char* path, u64 max_size, std::vector<u8>* data, bool allow_empty)
{
    u64 size = 0;
    data->clear();
    MediaFile* file = open_whole_file(path, max_size, allow_empty, &size);

    if (!IsValidPointer(file))
        return false;

    data->resize((size_t)size);
    bool ok = (size == 0) || file->ReadExact(&(*data)[0], size);
    SafeDelete(file);

    if (!ok)
        data->clear();

    return ok;
}

bool MediaFile::ReadFile(const char* path, u64 max_size, std::string* data, bool allow_empty)
{
    u64 size = 0;
    data->clear();
    MediaFile* file = open_whole_file(path, max_size, allow_empty, &size);

    if (!IsValidPointer(file))
        return false;

    data->resize((size_t)size);
    bool ok = (size == 0) || file->ReadExact(&(*data)[0], size);
    SafeDelete(file);

    if (!ok)
        data->clear();

    return ok;
}

static bool unused_sibling(const std::string& path, std::string* name)
{
    u64 stamp = (u64)std::chrono::steady_clock::now().time_since_epoch().count();

    for (int i = 0; i < 100; i++)
    {
        *name = path + format_string(".tmp.%lu.%llx", get_process_id(), (unsigned long long)(stamp + i));

        if (!MediaFile::Exists(name->c_str()))
            return true;
    }

    return false;
}

bool MediaFile::CreateTemporary(const std::string& path, std::string* temporary)
{
    std::string name;
    temporary->clear();

    if (!unused_sibling(path, &name))
        return false;

#if defined(__LIBRETRO__)
    MediaFile* file = OpenNewFile(name.c_str());

    if (!IsValidPointer(file))
        return false;

    SafeDelete(file);
#else
    if (!create_file_exclusive_utf8(name.c_str(), "", 0))
        return false;
#endif

    *temporary = name;
    return true;
}

bool MediaFile::CanWriteToFolder(const std::string& folder)
{
    std::string probe = path_join(folder, ".geardox_write_test");
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
    {
        std::string directory;

        if (!unused_sibling(probe, &directory) || !MediaFileLibretro::MakeDirectory(directory.c_str(), true))
            return false;

        probe = path_join(directory, "test");
        MediaFile* file = OpenNewFile(probe.c_str());
        bool writable = IsValidPointer(file) && file->WriteAt(0, "x", 1) && file->Flush();

        if (IsValidPointer(file))
        {
            SafeDelete(file);
            RemoveFile(probe.c_str());
        }

        DeleteDirectory(directory.c_str());
        return writable;
    }
#endif

    std::string temporary;

    if (!unused_sibling(probe, &temporary))
        return false;

    FILE* file = fopen_utf8(temporary.c_str(), "wbx");

    if (!IsValidPointer(file))
        return false;

    bool writable = fputc('x', file) != EOF;
    writable = (fclose(file) == 0) && writable;
    RemoveFile(temporary.c_str());
    return writable;
}

bool MediaFile::WriteFileAtomic(const char* path, const void* data, u64 size)
{
    std::string temporary;

    if (!CreateTemporary(path, &temporary))
        return false;

    MediaFile* file = OpenNewFile(temporary.c_str());
    bool ok = IsValidPointer(file) && ((size == 0) || file->WriteAt(0, data, size)) && file->Flush();
    SafeDelete(file);
    ok = ok && MoveIntoPlace(temporary.c_str(), path);

    if (!ok)
        RemoveFile(temporary.c_str());

    return ok;
}

bool MediaFile::InstallNew(const char* temporary, const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
    {
        std::string lock = std::string(path) + ".install";

        if (!MakeDirectoryExclusive(lock.c_str()))
            return false;

        bool installed = !Exists(path) && RenameFile(temporary, path);
        DeleteDirectory(lock.c_str());
        return installed;
    }
#endif

#if defined(_WIN32)
    return MoveFileW(utf8_to_wstring(temporary).c_str(), utf8_to_wstring(path).c_str()) != 0;
#elif defined(__APPLE__) && defined(RENAME_EXCL)
    return renamex_np(temporary, path, RENAME_EXCL) == 0;
#elif defined(PROCESS_UTILS_POSIX)
    if (link(temporary, path) != 0)
        return false;

    RemoveFile(temporary);
    return true;
#else
    return false;
#endif
}

bool MediaFile::MoveIntoPlace(const char* temporary, const char* path)
{
    if (IsDirectory(path))
        return false;

    if (RenameFile(temporary, path))
        return true;

#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface() && Exists(path))
    {
        std::string old;

        if (!unused_sibling(path, &old) || !RenameFile(path, old.c_str()))
            return false;

        if (RenameFile(temporary, path))
        {
            RemoveFile(old.c_str());
            return true;
        }

        if (!RenameFile(old.c_str(), path))
            Error("Unable to restore %s, original retained at %s", path, old.c_str());
    }
#endif

    return false;
}

bool MediaFile::RenameFile(const char* from, const char* to)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::RenameFile(from, to);
#endif

    return rename_file_utf8(from, to);
}

bool MediaFile::RemoveFile(const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::RemoveFile(path);
#endif

    return remove_file_utf8(path);
}

bool MediaFile::MakeDirectory(const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::MakeDirectory(path);
#endif

    return MediaFileNative::MakeDirectory(path);
}

bool MediaFile::MakeDirectories(const char* path)
{
    if (!IsValidPointer(path) || (path[0] == '\0'))
        return false;

    if (IsDirectory(path))
        return true;

    std::string parent = path_directory(trim_trailing_separators(path));

    if ((parent != path) && (parent != ".") && !parent.empty() && !MakeDirectories(parent.c_str()))
        return false;

    return MakeDirectory(path);
}

bool MediaFile::MakeDirectoryExclusive(const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::MakeDirectory(path, true);
#endif
#if defined(_WIN32)
    return _wmkdir(utf8_to_wstring(path).c_str()) == 0;
#else
    return mkdir(path, 0700) == 0;
#endif
}

static std::string lock_owner()
{
    static const u64 token = (u64)std::chrono::steady_clock::now().time_since_epoch().count();
    return format_string("%lu %llu\n", get_process_id(), (unsigned long long)token);
}

bool MediaFile::IsLockedElsewhere(const char* path)
{
    std::string text;

    if (!ReadFile(path, 128, &text, true))
        return Exists(path);

    unsigned long owner = strtoul(text.c_str(), NULL, 10);
    return (owner == 0) || is_process_running(owner);
}

bool MediaFile::TakeLock(const char* path)
{
    if (!MakeDirectories(path_directory(path).c_str()))
        return false;

    std::string claim = std::string(path) + ".claim";

    if (!MakeDirectoryExclusive(claim.c_str()))
        return false;

    bool ok = !IsLockedElsewhere(path);
    std::string owner = lock_owner();

    if (ok)
        ok = WriteFileAtomic(path, owner.data(), owner.size());

    DeleteDirectory(claim.c_str());
    return ok;
}

void MediaFile::ReleaseLock(const char* path)
{
    std::string text;

    if (ReadFile(path, 128, &text) && (text == lock_owner()))
        RemoveFile(path);
}

void MediaFile::RemoveTree(const char* path)
{
    std::vector<std::string> folders;
    std::vector<std::string> files;

    if (!IsValidPointer(path) || (path[0] == '\0') || !ListDirectory(path, folders, files))
        return;

    for (size_t i = 0; i < files.size(); i++)
        RemoveFile(path_join(path, files[i]).c_str());

    for (size_t i = 0; i < folders.size(); i++)
    {
        std::string folder = path_join(path, folders[i]);

        if (IsFolderLink(folder.c_str()))
            RemoveFile(folder.c_str());
        else
            RemoveTree(folder.c_str());
    }

    DeleteDirectory(path);
}

bool MediaFile::DeleteDirectory(const char* path)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::RemoveFile(path);
#endif

    return MediaFileNative::DeleteDirectory(path);
}

bool MediaFile::SetModified(const char* path, s64 modified)
{
#if defined(__LIBRETRO__)
    if (MediaFileLibretro::HasVfsInterface())
        return MediaFileLibretro::SetModified(path, modified);
#endif

    return MediaFileNative::SetModified(path, modified);
}

void MediaFile::SetVfsInterface(const retro_vfs_interface* iface, unsigned version)
{
#if defined(__LIBRETRO__)
    MediaFileLibretro::SetVfsInterface(iface, version);
#else
    (void)iface;
    (void)version;
#endif
}

bool MediaFile::ReadExact(void* buffer, u64 size)
{
    if ((size > (u64)SIZE_MAX) || (!IsValidPointer(buffer) && (size != 0)))
        return false;

    u8* destination = reinterpret_cast<u8*>(buffer);
    u64 total = 0;

    while (total < size)
    {
        s64 read = Read(destination + total, size - total);
        if ((read <= 0) || ((u64)read > (size - total)))
            return false;

        total += (u64)read;
    }

    return true;
}

bool MediaFile::ReadAt(u64 offset, void* buffer, u64 size)
{
    if (!CanSeek() || (offset > (u64)INT64_MAX))
        return false;

    if (!Seek((s64)offset))
        return false;

    return ReadExact(buffer, size);
}

bool MediaFile::WriteAt(u64 offset, const void* buffer, u64 size)
{
    if (!CanSeek() || (offset > (u64)INT64_MAX) || (size > (u64)INT64_MAX) || !IsValidPointer(buffer))
        return false;

    if (!Seek((s64)offset))
        return false;

    return Write(buffer, size) == (s64)size;
}
