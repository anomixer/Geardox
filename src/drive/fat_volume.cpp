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
#include "fat_volume.h"
#include "fat_image.h"
#include "../media/media_file.h"

static const u8 k_fat_volume_dot[11] = { '.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ' };
static const u8 k_fat_volume_dot_dot[11] = { '.', '.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ' };

static void write_entry(u8* entry, const u8* short_name, u8 attributes, s64 modified, u32 cluster, u32 size)
{
    u16 date = 0;
    u16 time_value = 0;
    host_time_to_dos(modified, &date, &time_value);
    dos_fs_write_entry(entry, short_name, attributes, date, time_value, cluster, size);
}

FatVolume::FatVolume()
{
    InitPointer(m_raw);
    memset(&m_fs, 0, sizeof(m_fs));
    m_fat = 0;
    m_next = 2;
    Clear();
}

bool FatVolume::Open(u8* raw, u32 size, u32 sector_size)
{
    InitPointer(m_raw);
    Clear();

    if (!IsValidPointer(raw) || (sector_size != k_dos_sector_size) || !dos_fs_fat12_open(raw, size, &m_fs))
        return Fail(FAT_VOLUME_NOT_FAT);

    if (((u64)m_fs.sectors * k_dos_sector_size > size) || ((((m_fs.clusters + 2) * 3) + 1) / 2 > m_fs.fat_size) ||
        (m_fs.fat[0] < 0xF0) || (m_fs.fat[1] != 0xFF) || (m_fs.fat[2] != 0xFF))
        return Fail(FAT_VOLUME_NOT_FAT);

    m_raw = raw;
    m_fat = (u32)(m_fs.fat - raw);
    m_next = 2;
    return true;
}

bool FatVolume::AddFolder(const char* path)
{
    if (!IsValidPointer(m_raw))
        return false;

    Clear();

    if (!IsValidPointer(path) || !Walk(path, 0))
        return Fail(FAT_VOLUME_UNREADABLE, IsValidPointer(path) ? path : "");

    return Write();
}

bool FatVolume::AddFiles(const std::vector<std::string>& paths)
{
    if (!IsValidPointer(m_raw))
        return false;

    Clear();

    for (size_t i = 0; (i < paths.size()) && !m_overflow; i++)
    {
        if (MediaFile::IsDirectory(paths[i].c_str()))
            m_result.left_out++;
        else
            AddItem(0, paths[i], path_filename(paths[i]), false);
    }

    return Write();
}

const FatVolume_Result& FatVolume::GetResult() const
{
    return m_result;
}

void FatVolume::Clear()
{
    m_items.clear();
    m_items.resize(1);
    m_items[0].directory = true;
    m_items[0].size = 0;
    m_items[0].modified = 0;
    m_items[0].replaces = 0;
    memset(m_items[0].short_name, ' ', sizeof(m_items[0].short_name));
    m_overflow = false;
    m_result.error = FAT_VOLUME_OK;
    m_result.files = 0;
    m_result.folders = 0;
    m_result.renamed = 0;
    m_result.replaced = 0;
    m_result.left_out = 0;
    m_result.free_entries = 0;
    m_result.needed = 0;
    m_result.free = 0;
    m_result.path.clear();
}

bool FatVolume::Fail(FatVolume_Error error, const std::string& path)
{
    m_result.error = error;
    m_result.path = path;
    return false;
}

bool FatVolume::Walk(const std::string& path, u32 directory)
{
    std::vector<std::string> folders;
    std::vector<std::string> files;

    if (!MediaFile::ListDirectory(path.c_str(), folders, files))
        return false;

    for (size_t i = 0; (i < files.size()) && !m_overflow; i++)
    {
        if (dos_fs_is_clutter(files[i]))
            continue;

        std::string item(path);
        append_path_component(item, files[i].c_str());
        AddItem(directory, item, files[i], false);
    }

    for (size_t i = 0; (i < folders.size()) && !m_overflow; i++)
    {
        std::string item(path);
        append_path_component(item, folders[i].c_str());

        if (dos_fs_is_clutter(folders[i]) || dos_fs_is_save_folder(item) || MediaFile::IsFolderLink(item.c_str()))
            continue;

        u32 folder = AddItem(directory, item, folders[i], true);

        if ((folder != 0) && !Walk(item, folder))
            m_result.left_out++;
    }

    return true;
}

u32 FatVolume::AddItem(u32 directory, const std::string& path, const std::string& name, bool is_directory)
{
    u64 size = 0;
    s64 modified = 0;

    if (!MediaFile::GetFileInfo(path.c_str(), &size, &modified))
    {
        m_result.left_out++;
        return 0;
    }

    if (m_items.size() >= k_fat_volume_max_items)
    {
        m_overflow = true;
        return 0;
    }

    u32 index = (u32)m_items.size();
    m_items.resize(index + 1);
    FatVolume_Item& item = m_items[index];
    item.name = name;
    item.path = path;
    item.directory = is_directory;
    item.size = is_directory ? 0 : size;
    item.modified = modified;
    item.replaces = 0;
    memset(item.short_name, ' ', sizeof(item.short_name));
    m_items[directory].children.push_back(index);
    return index;
}

bool FatVolume::Write()
{
    ClearRootTail();
    MatchReplacements();
    AssignNames(0, "");

    u64 clusters = 0;
    u32 entries = 0;
    u32 freed = 0;
    CountNeeded(0, &clusters, &entries, &freed);
    m_result.needed = clusters * m_fs.cluster_size;
    m_result.free = (u64)(CountFreeClusters() + freed) * m_fs.cluster_size;
    m_result.free_entries = CountFreeRootEntries();

    if (m_overflow || (m_result.needed > m_result.free))
        return Fail(FAT_VOLUME_FULL);

    if (entries > m_result.free_entries)
        return Fail(FAT_VOLUME_ROOT_FULL);

    const std::vector<u32>& children = m_items[0].children;

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];

        if (item.replaces != 0)
            FreeChain(read_u16_le(m_raw + item.replaces + 26));
    }

    return WriteDirectory(0, 0);
}

void FatVolume::MatchReplacements()
{
    const std::vector<u32>& children = m_items[0].children;

    for (size_t i = 0; i < children.size(); i++)
    {
        FatVolume_Item& item = m_items[children[i]];

        if (item.directory)
            continue;

        std::vector<std::string> names(1, item.name);
        std::vector<bool> folders(1, false);
        std::vector<std::string> short_names;
        dos_fs_assign_names(names, folders, k_dos_fat_names, &short_names);
        const u8* short_name = (const u8*)short_names[0].data();
        u8* entry = FindRootFile(short_name);

        if (!IsValidPointer(entry) || (dos_fs_entry_name(short_name) != to_upper_ascii(item.name)))
            continue;

        u32 offset = (u32)(entry - m_raw);
        bool taken = false;

        for (size_t j = 0; (j < i) && !taken; j++)
            taken = m_items[children[j]].replaces == offset;

        if (taken)
            continue;

        item.replaces = offset;
        memcpy(item.short_name, short_name, sizeof(item.short_name));
    }
}

void FatVolume::AssignNames(u32 directory, const std::string& path)
{
    std::vector<u32> pending;
    std::vector<std::string> names;
    std::vector<bool> folders;
    std::vector<std::string> short_names;
    std::vector<u32>& children = m_items[directory].children;

    if (directory == 0)
        ListRootNames(&names, &folders);

    size_t existing = names.size();

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];

        if (item.replaces != 0)
            continue;

        pending.push_back(children[i]);
        names.push_back(item.name);
        folders.push_back(item.directory);
    }

    dos_fs_assign_names(names, folders, k_dos_fat_names, &short_names);

    for (size_t i = 0; i < pending.size(); i++)
        memcpy(m_items[pending[i]].short_name, short_names[existing + i].data(), sizeof(m_items[pending[i]].short_name));

    std::vector<std::pair<std::string, u32> > sorted;

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];
        std::string name = dos_fs_entry_name(item.short_name);

        if (item.directory && (dos_fs_join(path, name).size() > k_fat_max_path))
        {
            m_result.left_out += 1 + CountItems(children[i]);
            continue;
        }

        if (name != to_upper_ascii(item.name))
            m_result.renamed++;

        sorted.push_back(std::make_pair(std::string((const char*)item.short_name, sizeof(item.short_name)), children[i]));
    }

    std::sort(sorted.begin(), sorted.end());
    children.clear();

    for (size_t i = 0; i < sorted.size(); i++)
        children.push_back(sorted[i].second);

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];

        if (item.directory)
            AssignNames(children[i], dos_fs_join(path, dos_fs_entry_name(item.short_name)));
    }
}

void FatVolume::CountNeeded(u32 directory, u64* clusters, u32* entries, u32* freed) const
{
    const std::vector<u32>& children = m_items[directory].children;

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];

        if (item.replaces != 0)
            *freed += CountChain(read_u16_le(m_raw + item.replaces + 26));
        else if (directory == 0)
            (*entries)++;

        if (item.directory)
        {
            *clusters += GetClusters((u64)(item.children.size() + 2) * k_fat_entry_size);
            CountNeeded(children[i], clusters, entries, freed);
        }
        else
            *clusters += GetClusters(item.size);
    }
}

u32 FatVolume::CountItems(u32 directory) const
{
    const std::vector<u32>& children = m_items[directory].children;
    u32 count = (u32)children.size();

    for (size_t i = 0; i < children.size(); i++)
        count += CountItems(children[i]);

    return count;
}

bool FatVolume::WriteDirectory(u32 directory, u32 cluster)
{
    const std::vector<u32>& children = m_items[directory].children;

    for (size_t i = 0; i < children.size(); i++)
    {
        const FatVolume_Item& item = m_items[children[i]];
        u8* entry = NULL;

        if (directory != 0)
            entry = GetDirectoryEntry(cluster, (u32)i + 2);
        else if (item.replaces != 0)
            entry = m_raw + item.replaces;
        else
            entry = FindFreeRootEntry();

        if (item.directory)
        {
            u32 first = Allocate(GetClusters((u64)(item.children.size() + 2) * k_fat_entry_size));

            if (first == 0)
                return Fail(FAT_VOLUME_FULL);

            WriteChain(first, NULL, 0);
            write_entry(GetDirectoryEntry(first, 0), k_fat_volume_dot, k_fat_attribute_directory, item.modified,
                first, 0);
            write_entry(GetDirectoryEntry(first, 1), k_fat_volume_dot_dot, k_fat_attribute_directory, item.modified,
                cluster, 0);
            write_entry(entry, item.short_name, k_fat_attribute_directory, item.modified, first, 0);
            m_result.folders++;

            if (!WriteDirectory(children[i], first))
                return false;

            continue;
        }

        std::vector<u8> data;

        if (!MediaFile::ReadFile(item.path.c_str(), (u64)m_fs.clusters * m_fs.cluster_size, &data, true))
            return Fail(FAT_VOLUME_UNREADABLE, item.path);

        u32 count = GetClusters(data.size());
        u32 first = Allocate(count);

        if ((count > 0) && (first == 0))
            return Fail(FAT_VOLUME_FULL);

        WriteChain(first, data.data(), (u32)data.size());
        write_entry(entry, item.short_name, k_fat_attribute_archive, item.modified, first, (u32)data.size());
        m_result.files++;

        if (item.replaces != 0)
            m_result.replaced++;
    }

    return true;
}

void FatVolume::ListRootNames(std::vector<std::string>* names, std::vector<bool>* folders) const
{
    for (u32 i = 0; i < m_fs.root_entries; i++)
    {
        const u8* entry = GetRootEntry(i);

        if (entry[0] == 0)
            break;

        if ((entry[0] == k_fat_volume_deleted) || (entry[11] == k_fat_volume_long_name))
            continue;

        names->push_back(dos_fs_entry_name(entry));
        folders->push_back((entry[11] & k_fat_attribute_directory) != 0);
    }
}

void FatVolume::ClearRootTail()
{
    bool ended = false;

    for (u32 i = 0; i < m_fs.root_entries; i++)
    {
        u8* entry = GetRootEntry(i);

        if (ended)
            entry[0] = 0;
        else
            ended = entry[0] == 0;
    }
}

u8* FatVolume::GetRootEntry(u32 index) const
{
    return m_raw + m_fs.root + (index * k_fat_entry_size);
}

u8* FatVolume::FindRootFile(const u8* short_name) const
{
    u32 index = 0;
    std::string name;
    const u8* entry = NULL;

    while (IsValidPointer(entry = dos_fs_fat12_next(m_fs, &index, &name)))
    {
        if (memcmp(entry, short_name, 11) == 0)
            return m_raw + (entry - m_raw);
    }

    return NULL;
}

u8* FatVolume::FindFreeRootEntry() const
{
    for (u32 i = 0; i < m_fs.root_entries; i++)
    {
        u8* entry = GetRootEntry(i);

        if ((entry[0] == 0) || (entry[0] == k_fat_volume_deleted))
            return entry;
    }

    return NULL;
}

u32 FatVolume::CountFreeRootEntries() const
{
    u32 count = 0;

    for (u32 i = 0; i < m_fs.root_entries; i++)
    {
        const u8* entry = GetRootEntry(i);

        if ((entry[0] == 0) || (entry[0] == k_fat_volume_deleted))
            count++;
    }

    return count;
}

u8* FatVolume::GetDirectoryEntry(u32 cluster, u32 index) const
{
    u32 per_cluster = m_fs.cluster_size / k_fat_entry_size;

    for (u32 i = 0; i < index / per_cluster; i++)
        cluster = dos_fs_fat12_entry(m_fs.fat, cluster);

    return GetCluster(cluster) + ((index % per_cluster) * k_fat_entry_size);
}

u8* FatVolume::GetCluster(u32 cluster) const
{
    return m_raw + m_fs.data + ((cluster - 2) * m_fs.cluster_size);
}

u32 FatVolume::GetClusters(u64 size) const
{
    return (u32)((size + m_fs.cluster_size - 1) / m_fs.cluster_size);
}

void FatVolume::SetFatEntry(u32 cluster, u32 value)
{
    for (u32 i = 0; i < m_fs.fats; i++)
    {
        u8* entry = m_raw + m_fat + (i * m_fs.fat_size) + cluster + (cluster / 2);
        u32 old = read_u16_le(entry);
        u32 updated = (cluster & 1) ? ((old & 0x000F) | (value << 4)) : ((old & 0xF000) | (value & 0xFFF));
        write_u16_le(entry, (u16)updated);
    }
}

bool FatVolume::IsDataCluster(u32 cluster) const
{
    return (cluster >= 2) && (cluster < m_fs.clusters + 2);
}

u32 FatVolume::CountFreeClusters() const
{
    u32 count = 0;

    for (u32 cluster = 2; cluster < m_fs.clusters + 2; cluster++)
    {
        if (dos_fs_fat12_entry(m_fs.fat, cluster) == 0)
            count++;
    }

    return count;
}

u32 FatVolume::CountChain(u32 cluster) const
{
    u32 count = 0;

    while (IsDataCluster(cluster) && (count < m_fs.clusters))
    {
        count++;
        cluster = dos_fs_fat12_entry(m_fs.fat, cluster);
    }

    return count;
}

void FatVolume::FreeChain(u32 cluster)
{
    for (u32 count = 0; IsDataCluster(cluster) && (count < m_fs.clusters); count++)
    {
        u32 next = dos_fs_fat12_entry(m_fs.fat, cluster);
        SetFatEntry(cluster, 0);
        cluster = next;
    }
}

u32 FatVolume::Allocate(u32 count)
{
    u32 first = 0;
    u32 previous = 0;

    for (u32 i = 0; i < count; i++)
    {
        u32 cluster = 0;

        for (u32 j = 0; (j < m_fs.clusters) && (cluster == 0); j++)
        {
            u32 candidate = 2 + ((m_next - 2 + j) % m_fs.clusters);

            if (dos_fs_fat12_entry(m_fs.fat, candidate) == 0)
                cluster = candidate;
        }

        if (cluster == 0)
            return 0;

        SetFatEntry(cluster, k_fat_volume_end);

        if (previous != 0)
            SetFatEntry(previous, cluster);
        else
            first = cluster;

        previous = cluster;
        m_next = cluster + 1;
    }

    return first;
}

void FatVolume::WriteChain(u32 cluster, const u8* data, u32 size)
{
    u32 offset = 0;

    for (u32 count = 0; IsDataCluster(cluster) && (count < m_fs.clusters); count++)
    {
        u8* target = GetCluster(cluster);
        u32 chunk = offset < size ? MIN(size - offset, m_fs.cluster_size) : 0;

        if (chunk > 0)
            memcpy(target, data + offset, chunk);

        memset(target + chunk, 0, m_fs.cluster_size - chunk);
        offset += chunk;
        cluster = dos_fs_fat12_entry(m_fs.fat, cluster);
    }
}
