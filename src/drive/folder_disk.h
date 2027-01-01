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
#include <set>
#include <string>
#include <vector>
#include "../common/common.h"
#include "fat_image.h"
#include "hard_disk_image.h"

class MediaFile;
struct FolderDisk_Point;

struct FolderDisk_Layer
{
    std::string folder;
    bool deletions;
    std::vector<std::string> names;
};

struct FolderDisk_File
{
    std::string path;
    std::string outcome;
    bool failed;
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
    std::string data;
    std::vector<FolderDisk_File> files;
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

class FolderDisk : public HardDiskSource
{
public:
    FolderDisk();
    ~FolderDisk();
    static FolderDisk* OpenSource(const char* source, const char* save_folder, const char* temp_folder,
        std::string* error, const char* key = NULL, bool write_saves = false, bool mark = false);
    static std::string GetDataFolder(const char* save_folder, const std::string& name, const std::string& key);
    static bool IsWritable(const std::string& folder);
    static bool HasSession(const std::string& data_folder);
    static bool DiscardSession(const std::string& data_folder);
    static bool IsLockedElsewhere(const std::string& data_folder);
    bool Recover(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
        const std::string& temporary, const std::string& path);
    bool Open(FatImage* tree, const std::vector<FolderDisk_Layer>& layers, const std::string& data_folder,
        const std::string& temporary, u64 free_size, const std::string& path);
    void SetTemporary(const std::string& folder);
    bool NeedsCheckpoint() const;
    bool Checkpoint(u64 session, u64 write, FolderDisk_Result* result);
    bool SavePoint(u64 session, u64 write, std::string* part, std::string* reason);
    bool FlushForRestore(u64 session, u64 write, std::string* reason);
    static bool LoadPoints(FolderDisk* const* disks, const std::string* parts, std::string* reason);
    void SetGuarded();
    bool IsGuarded() const;
    bool Close(u64 session, u64 write, bool resumed, FolderDisk_Result* result);
    void Discard();
    bool GetEndMark(u64* session, u64* write) const;
    const char* GetPath() const;
    const char* GetDataFolder() const;
    const FolderDisk_Result& GetRecovery() const;
    static const char* DescribeRecovery(const FolderDisk_Result& recovery);
    static void Describe(const FolderDisk_Result& result, const std::string& name, std::string* title, std::string* detail);
    static std::string DescribeFile(const FolderDisk_File& file);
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
    bool MakeLayout(const FatImage& disk, u64 session, u64 write, const std::set<int>* freed, std::string* data);
    bool SaveLayout(const std::string& data);
    void GetRest(const FatImage& disk, const std::vector<FatImage_Extent>& extents, bool old, const std::set<int>* freed,
        std::vector<FatImage_Extent>* rest);
    bool MakePoint(u64 session, u64 write, u64 budget, std::string* part, std::string* reason);
    bool ReadPoint(const std::string& part, bool state, FolderDisk_Point* point, std::string* reason);
    void UsePoint(FolderDisk_Point* point);
    bool LoadPointFile(std::string* reason);
    bool Rebuild(FatImage* disk, const std::map<std::string, FolderDisk_Item>& items,
        const std::map<std::string, std::string>& written, const std::set<std::string>& held);
    bool IsPresented(int entry, const std::string& path);
    void LoadWritten();
    bool SaveSession(u64 session, u64 write);
    void LoadSession(u64* session, u64* write) const;
    void RemoveSession();
    bool SetAside();
    bool LoadChanges();
    bool ReopenChanges();
    void CommitPoint(FolderDisk_Point* point);
    void DropChanges();
    bool WriteBack(u64 session, u64 write, FolderDisk_Result* result, std::map<std::string, std::string>* written,
        std::map<std::string, FolderDisk_Item>* routed, std::set<std::string>* held);
    bool IsSynced(const std::string& path, const FolderDisk_Item& item, const std::set<std::string>& kept) const;
    bool Route(const std::string& path, std::map<std::string, FolderDisk_Item>* items, FolderDisk_Item* item) const;
    u8 GetKind(const std::string& path, std::string* rest) const;
    std::string GetKindPath(u8 kind, const std::string& rest) const;
    std::string GetLayoutPath() const;
    std::string GetDiskPath(const char* name) const;

private:
    FatImage* m_tree;
    std::vector<FolderDisk_Layer> m_layers;
    std::string m_data;
    std::string m_path;
    std::string m_temporary;
    FatImage_Volume m_volume;
    std::string m_layout;
    std::map<std::string, FolderDisk_Item> m_items;
    std::set<std::string> m_carried;
    std::map<std::string, u64> m_written;
    std::map<std::string, FolderDisk_Item> m_loaded;
    std::map<std::string, FolderDisk_Item> m_synced;
    std::map<u32, u32> m_fresh;
    u64 m_loaded_time;
    MediaFile* m_changes;
    std::map<u32, u32> m_slots;
    std::map<u32, FolderDisk_Rest> m_rest;
    u64 m_end_session;
    u64 m_end_write;
    bool m_locked;
    bool m_left;
    bool m_resumed;
    bool m_guarded;
    bool m_point;
    bool m_based;
    bool m_synced_known;
    bool m_stale;
    bool m_replaced;
    FolderDisk_Result m_recovery;
    std::string m_error;
};

#endif /* FOLDER_DISK_H */
