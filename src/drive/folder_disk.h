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

#ifndef FOLDER_DISK_H
#define FOLDER_DISK_H

#include <map>
#include <string>
#include <vector>
#include "../common/common.h"
#include "fat_image.h"
#include "hard_disk_image.h"

class MediaFile;

struct FolderDisk_Layer
{
    std::string folder;
    bool deletions;
    std::vector<std::string> names;
};

struct FolderDisk_Result
{
    bool done;
    bool refused;
    bool kept;
    u32 written;
    u32 deleted;
    u32 directories;
    u32 failed;
    std::string path;
    std::vector<std::string> notes;
};

struct FolderDisk_Item
{
    int entry;
    bool directory;
    u32 size;
    u16 date;
    u16 time;
    u32 first_cluster;
    u8 layer;
    std::string host;
    std::string children;
};

struct FolderDisk_Rest
{
    u64 offset;
    u32 skip;
};

struct FolderDisk_Rebase
{
    std::vector<FolderDisk_Layer> layers;
    std::string data;
    std::string path;
    std::string temporary;
};

class FolderDisk : public HardDiskSource
{
public:
    FolderDisk();
    ~FolderDisk();
    static FolderDisk* OpenSource(const char* source, const char* save_folder, const char* temp_folder,
        std::string* error);
    static std::string GetDataFolder(const char* save_folder, const std::string& name, const std::string& key);
    static bool IsWritable(const std::string& folder);
    static bool HasSession(const std::string& data_folder);
    static bool IsLockedElsewhere(const std::string& data_folder);
    bool Recover(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
        const std::string& temporary);
    bool Open(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
        const std::string& temporary, u64 free_size, const std::string& path);
    void SetTemporary(const std::string& folder);
    void Begin(u64 session);
    void Mark(u64 session, u64 write);
    bool CanRebase(u64 session, u64 write, u32* blocks, std::string* reason);
    void TakeRebase(FolderDisk_Rebase* rebase);
    static FolderDisk* Rebase(const FolderDisk_Rebase& rebase, u64 session, u64 write, std::string* error);
    static FolderDisk* Reopen(const FolderDisk_Rebase& rebase, u64 session, std::string* error);
    bool Close(u64 session, u64 write, bool resumed, FolderDisk_Result* result);
    void Discard();
    bool GetEndMark(u64* session, u64* write) const;
    const char* GetPath() const;
    const char* GetDataFolder() const;
    const FolderDisk_Result& GetRecovery() const;
    static const char* DescribeRecovery(const FolderDisk_Result& recovery);
    const char* GetError() const;
    u32 GetLeftOut() const;
    std::string GetHostPath(const std::string& dos_path) const;
    u32 GetBlocks() const;
    bool Read(u32 lba, u8* buffer, u32 count);
    bool Store(u32 lba, const u8* buffer);
    bool Sync();
    bool ReadVolume(const FatImage_Volume& volume, u32 lba, u8* buffer, u32 count, bool changes);

private:
    bool Fail(const char* format, ...);
    bool TakeLock();
    void ReleaseLock();
    void Clear();
    void AddItems();
    bool LoadLayout(bool strict);
    bool LoadLayoutData(const std::string& data, bool strict);
    bool SaveLayout(const FatImage& disk, u64 session, u64 write);
    bool RecordTree(u64 session);
    FatImage* LoadTree(u64 session, std::string* reason, std::vector<FolderDisk_Layer>* layers, bool* rebased);
    FatImage* LoadLogTree(std::string* layout, std::vector<FolderDisk_Layer>* layers, bool* rebased, std::string* reason);
    bool LoadPoint(u64 session, u64 write, std::vector<FolderDisk_Layer>* layers, std::string* reason);
    std::string FindLog(u64 session) const;
    bool ReplayLog(u64 session, u64 write);
    bool StoreBlob(const std::string& data, std::string* path);
    bool SaveVersion(const std::string& target);
    bool IsPresented(int entry, const std::string& path);
    bool Archive(u64 session);
    void Prune();
    void GetRest(const FatImage& disk, const std::vector<FatImage_Extent>& extents, bool old, std::vector<FatImage_Extent>* rest);
    bool SaveSession(u64 session, u64 write);
    void LoadSession(u64* session, u64* write) const;
    void SetAside();
    bool LoadChanges();
    bool WriteBack(u64 session, u64 write, FolderDisk_Result* result);
    bool Route(const std::string& path, std::map<std::string, FolderDisk_Item>* items, FolderDisk_Item* item) const;
    bool IsTouched(const std::vector<FatImage_Extent>& extents, size_t* next, int file) const;
    std::string GetChangesPath() const;
    std::string GetLayoutPath() const;
    std::string GetLockPath() const;
    std::string GetSessionPath() const;
    std::string GetHistoryPath(const char* name) const;
    std::string GetHistoryPath(u64 session, const char* extension) const;

private:
    FatImage* m_tree;
    std::vector<FolderDisk_Layer> m_layers;
    std::string m_data;
    std::string m_path;
    std::string m_temporary;
    FatImage_Volume m_volume;
    std::map<std::string, FolderDisk_Item> m_items;
    MediaFile* m_changes;
    std::map<u32, u32> m_slots;
    u32 m_log_slots;
    u64 m_log_session;
    u64 m_session;
    u64 m_marked;
    bool m_rebased;
    bool m_prune;
    std::map<u32, FolderDisk_Rest> m_rest;
    u64 m_end_session;
    u64 m_end_write;
    bool m_locked;
    bool m_left;
    bool m_resumed;
    FolderDisk_Result m_recovery;
    std::string m_error;
};

#endif /* FOLDER_DISK_H */
