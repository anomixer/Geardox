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

#ifndef KEY_MAP_H
#define KEY_MAP_H

#include <string>
#include "../common/common.h"

#define GDOX_HOST_KEY_COUNT 0xE8
#define GDOX_KEY_MAP_TARGETS 4

typedef void (*GDOX_Key_Event_Fn)(void* context, GDOX_Keys key, bool pressed);

enum GDOX_Key_Map_Layer
{
    GDOX_KEY_MAP_BUILT_IN = 0,
    GDOX_KEY_MAP_GLOBAL,
    GDOX_KEY_MAP_GAME,
    GDOX_KEY_MAP_USER,
    GDOX_KEY_MAP_LAYER_COUNT
};

struct GDOX_Key_Map_Entry
{
    bool set;
    u8 count;
    u8 keys[GDOX_KEY_MAP_TARGETS];
};

class KeyMap
{
public:
    KeyMap();
    void Init(GDOX_Key_Event_Fn callback, void* context);
    void HostKeyPressed(u16 usage);
    void HostKeyReleased(u16 usage);
    GDOX_Key_Map_Entry GetPadEntry(GDOX_Keys key, GDOX_Key_Map_Layer* layer = NULL) const;
    void SetVirtualKey(GDOX_Keys key, bool pressed);
    void PadKeyPressed(GDOX_Keys key);
    void PadKeyReleased(GDOX_Keys key);
    void IgnoreHostKey(u16 usage);
    void DiscardDeferredHostKeys();
    bool IsHostKeyDown(u16 usage) const;
    void ReleaseAll();
    void Suspend();
    void Resync();
    void SetBlocked(bool blocked);
    bool IsBlocked() const;
    void SetEnabled(bool enabled);
    bool IsEnabled() const;
    void ResetBuiltIn();
    bool SetLayer(GDOX_Key_Map_Layer layer, const char* text, std::string* error);
    std::string GetLayer(GDOX_Key_Map_Layer layer) const;
    std::string GetMerged() const;
    void ClearLayer(GDOX_Key_Map_Layer layer);
    bool IsLayerEmpty(GDOX_Key_Map_Layer layer) const;
    void SetEntry(GDOX_Key_Map_Layer layer, u16 usage, const GDOX_Key_Map_Entry& entry);
    const GDOX_Key_Map_Entry& GetLayerEntry(GDOX_Key_Map_Layer layer, u16 usage) const;
    const GDOX_Key_Map_Entry& GetEntry(u16 usage, GDOX_Key_Map_Layer* layer = NULL) const;
    bool Bind(u16 usage, const GDOX_Keys* keys, int count);
    bool Unbind(u16 usage, GDOX_Keys key);
    bool RestoreBuiltIn(u16 usage);
    void SetEditLayer(GDOX_Key_Map_Layer layer);
    GDOX_Key_Map_Layer GetEditLayer() const;
    bool IsChanged(GDOX_Key_Map_Layer layer) const;
    void SetChanged(GDOX_Key_Map_Layer layer, bool changed);
    bool LoadFiles(const char* user_path, const char* game_text, std::string* error);
    bool LoadGlobalFile(const char* path, std::string* error);
    bool SaveFile(GDOX_Key_Map_Layer layer, const char* path);

    static bool IsHostKey(u16 usage);
    static int FindHostKey(const char* name);
    static const char* GetHostKeyName(u16 usage);
    static const char* GetHostKeyLabel(u16 usage);
    static int FindKey(const char* name);
    static const char* GetKeyName(GDOX_Keys key);
    static const char* GetKeyLabel(GDOX_Keys key);
    static bool ParseEntry(const std::string& host, const std::string& value, u16* usage, GDOX_Key_Map_Entry* entry,
        std::string* error);
    static std::string FormatTargets(const GDOX_Key_Map_Entry& entry);

private:
    const GDOX_Key_Map_Entry& GetEntryUpTo(int top, u16 usage, GDOX_Key_Map_Layer* layer) const;
    const GDOX_Key_Map_Entry& GetActiveEntry(u16 usage, GDOX_Key_Map_Layer* layer = NULL) const;
    const GDOX_Key_Map_Entry& GetBaseEntry(GDOX_Key_Map_Layer layer, u16 usage) const;
    void SetEditEntry(u16 usage, const GDOX_Key_Map_Entry& entry);
    void PressHostTargets(u16 usage);
    int FindBuiltInHostKey(u8 key) const;
    void FlushDeferredHostKeys();
    static bool IsDeferredHostKey(u16 usage);
    void PressKey(u8 key);
    void ReleaseKey(u8 key);
    void SyncKey(u8 key);
    static bool IsModifier(u8 key);
    static bool SameTargets(const GDOX_Key_Map_Entry& a, const GDOX_Key_Map_Entry& b);
    std::string FormatLayers(int first, int last) const;

private:
    GDOX_Key_Map_Entry m_layers[GDOX_KEY_MAP_LAYER_COUNT][GDOX_HOST_KEY_COUNT];
    GDOX_Key_Map_Entry m_host_targets[GDOX_HOST_KEY_COUNT];
    bool m_host_down[GDOX_HOST_KEY_COUNT];
    bool m_host_deferred[GDOX_HOST_KEY_COUNT];
    GDOX_Key_Map_Entry m_pad_targets[GDOX_KEY_COUNT];
    int m_references[GDOX_KEY_COUNT];
    bool m_enabled;
    bool m_blocked;
    bool m_changed[GDOX_KEY_MAP_LAYER_COUNT];
    GDOX_Key_Map_Layer m_edit_layer;
    GDOX_Key_Event_Fn m_callback;
    void* m_context;
};

#endif /* KEY_MAP_H */
