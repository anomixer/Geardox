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
#include "game_descriptor.h"
#include "../drive/dos_fs.h"
#include "media_file.h"
#include "../input/gamepad_keys.h"
#include "../input/key_map.h"
#include "../system/machine_profiles.h"

enum Descriptor_Key_Type
{
    DESCRIPTOR_TEXT = 0,
    DESCRIPTOR_PATH,
    DESCRIPTOR_LIST,
    DESCRIPTOR_CHOICE,
    DESCRIPTOR_NUMBER,
    DESCRIPTOR_MODEL,
    DESCRIPTOR_CPU,
    DESCRIPTOR_RAM,
    DESCRIPTOR_SOUND,
    DESCRIPTOR_VIDEO,
    DESCRIPTOR_SCALE,
    DESCRIPTOR_MOUSE,
    DESCRIPTOR_JOYSTICK,
    DESCRIPTOR_CD_SPEED,
    DESCRIPTOR_FRAME,
    DESCRIPTOR_DOS_VERSION,
    DESCRIPTOR_DOS_DIR,
    DESCRIPTOR_KEYBOARD,
    DESCRIPTOR_GAMEPAD_TARGET
};

struct Descriptor_Key
{
    const char* section;
    const char* key;
    Descriptor_Key_Type type;
    const char* choices;
    int min;
    int max;
};

static const Descriptor_Key k_descriptor_keys[] =
{
    { "geardox", "version", DESCRIPTOR_NUMBER, NULL, 1, 1000 },
    { "game", "name", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "game", "source", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "game", "folder", DESCRIPTOR_DOS_DIR, NULL, 0, 0 },
    { "game", "free_mb", DESCRIPTOR_NUMBER, NULL, 16, 1024 },
    { "game", "save_files_dir", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "game", "save_states_dir", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "game", "screenshots_dir", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "game", "video_recording_dir", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "game", "auto_save_state", DESCRIPTOR_CHOICE, "off,on", 0, 0 },
    { "game", "auto_load_state", DESCRIPTOR_CHOICE, "off,on", 0, 0 },
    { "game", "write_back", DESCRIPTOR_CHOICE, "folder,saves", 0, 0 },
    { "machine", "model", DESCRIPTOR_MODEL, NULL, 0, 0 },
    { "machine", "cpu_mhz", DESCRIPTOR_CPU, NULL, 0, 0 },
    { "machine", "turbo", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "machine", "ram_mb", DESCRIPTOR_RAM, NULL, 0, 0 },
    { "machine", "fpu", DESCRIPTOR_CHOICE, "none,80387", 0, 0 },
    { "machine", "floppy_a_type", DESCRIPTOR_CHOICE, "360k,1200k,720k,1440k,2880k", 0, 0 },
    { "machine", "floppy_b_type", DESCRIPTOR_CHOICE, "360k,1200k,720k,1440k,2880k", 0, 0 },
    { "machine", "cdrom_speed", DESCRIPTOR_CD_SPEED, NULL, 0, 0 },
    { "machine", "drive_timing", DESCRIPTOR_CHOICE, "real,fast", 0, 0 },
    { "machine", "video", DESCRIPTOR_VIDEO, NULL, 0, 0 },
    { "machine", "cga_output", DESCRIPTOR_CHOICE, "auto,rgb,composite", 0, 0 },
    { "machine", "voodoo", DESCRIPTOR_CHOICE, "on,off,voodoo2,voodoo2_sli", 0, 0 },
    { "machine", "prefetch", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "machine", "glide_driver_file", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "video", "scale", DESCRIPTOR_SCALE, NULL, 1, 20 },
    { "video", "shader", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "video", "aspect_ratio", DESCRIPTOR_CHOICE, "1:1,4:3,16:9,16:10", 0, 0 },
    { "video", "native_resolution", DESCRIPTOR_CHOICE, "off,on", 0, 0 },
    { "sound", "card", DESCRIPTOR_SOUND, NULL, 0, 0 },
    { "sound", "irq", DESCRIPTOR_CHOICE, "5,7", 0, 0 },
    { "sound", "dma", DESCRIPTOR_CHOICE, "1,3", 0, 0 },
    { "sound", "mpu", DESCRIPTOR_CHOICE, "on,uart,off", 0, 0 },
    { "sound", "gus", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "gus_software_file", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "sound", "dss", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "midi", DESCRIPTOR_CHOICE, "gm,mt32", 0, 0 },
    { "sound", "midi_out", DESCRIPTOR_CHOICE, "builtin,external", 0, 0 },
    { "sound", "midi_port", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "sound", "mt32_model", DESCRIPTOR_CHOICE, "auto,mt32_old,mt32_new,cm32l", 0, 0 },
    { "sound", "mt32_rom_dir", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "sound", "gm_soundfont_file", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "sound", "master_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "fm_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "pcm_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "cdda_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "buzzer_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "gus_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "dss_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "mt32_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "gm_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "awe32_volume", DESCRIPTOR_NUMBER, NULL, 0, 200 },
    { "sound", "fm_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "pcm_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "cdda_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "buzzer_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "gus_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "dss_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "mt32_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "gm_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "sound", "awe32_mute", DESCRIPTOR_CHOICE, "on,off", 0, 0 },
    { "network", "card", DESCRIPTOR_CHOICE, "none,ne2000", 0, 0 },
    { "network", "port", DESCRIPTOR_CHOICE, "300,320,340,360", 0, 0 },
    { "network", "irq", DESCRIPTOR_CHOICE, "3,4,5,9,10,11,12,15", 0, 0 },
    { "network", "com1", DESCRIPTOR_CHOICE, "none,null_modem,modem", 0, 0 },
    { "network", "com2", DESCRIPTOR_CHOICE, "none,null_modem,modem", 0, 0 },
    { "input", "mouse", DESCRIPTOR_MOUSE, NULL, 0, 0 },
    { "input", "mouse_sensitivity", DESCRIPTOR_NUMBER, NULL, 1, 15 },
    { "input", "joystick", DESCRIPTOR_JOYSTICK, NULL, 0, 0 },
    { "pad1", "use", DESCRIPTOR_CHOICE, "keys,joystick", 0, 0 },
    { "pad1", "mouse_speed", DESCRIPTOR_NUMBER, NULL, 1, 15 },
    { "pad1", "mouse_dead_zone", DESCRIPTOR_NUMBER, NULL, 0, 50 },
    { "pad1", "mouse", DESCRIPTOR_CHOICE, "off,left_stick,right_stick,dpad", 0, 0 },
    { "pad2", "use", DESCRIPTOR_CHOICE, "keys,off", 0, 0 },
    { "pad2", "mouse_speed", DESCRIPTOR_NUMBER, NULL, 1, 15 },
    { "pad2", "mouse_dead_zone", DESCRIPTOR_NUMBER, NULL, 0, 50 },
    { "pad2", "mouse", DESCRIPTOR_CHOICE, "off,left_stick,right_stick,dpad", 0, 0 },
    { "dos", "memory", DESCRIPTOR_CHOICE, "none,xms,umb,ems", 0, 0 },
    { "dos", "ems_kb", DESCRIPTOR_NUMBER, NULL, 16, 32768 },
    { "dos", "ems_frame", DESCRIPTOR_FRAME, NULL, 0, 0 },
    { "dos", "files", DESCRIPTOR_NUMBER, NULL, 8, 255 },
    { "dos", "buffers", DESCRIPTOR_NUMBER, NULL, 1, 99 },
    { "dos", "version", DESCRIPTOR_DOS_VERSION, NULL, 0, 0 },
    { "dos", "system", DESCRIPTOR_CHOICE, "freedos,msdos", 0, 0 },
    { "dos", "system_files", DESCRIPTOR_CHOICE, "visible,hidden", 0, 0 },
    { "dos", "cache", DESCRIPTOR_CHOICE, "off,on", 0, 0 },
    { "dos", "keyboard", DESCRIPTOR_KEYBOARD, NULL, 0, 0 },
    { "drives", "floppy_a", DESCRIPTOR_LIST, NULL, 0, 0 },
    { "drives", "floppy_b", DESCRIPTOR_LIST, NULL, 0, 0 },
    { "drives", "hdd_primary_slave", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "drives", "hdd_secondary_slave", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "drives", "cdrom", DESCRIPTOR_LIST, NULL, 0, 0 },
    { "drives", "cdrom_label", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "drives", "leave_out", DESCRIPTOR_LIST, NULL, 0, 0 },
    { "run", "exe", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "run", "voodoo_exe", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "run", "args", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "run", "voodoo_args", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "run", "program", DESCRIPTOR_CHOICE, "game,voodoo", 0, 0 },
    { "run", "cwd", DESCRIPTOR_PATH, NULL, 0, 0 },
    { "run", "setup_exe", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "run", "setup_args", DESCRIPTOR_TEXT, NULL, 0, 0 },
    { "run", "on_exit", DESCRIPTOR_CHOICE, "prompt,poweroff,quit", 0, 0 },
    { "run", "boot", DESCRIPTOR_CHOICE, "c,a", 0, 0 }
};

static const char* const k_descriptor_hard_disks[GDOX_MAX_HARD_DISKS] = { NULL, "hdd_primary_slave", NULL, "hdd_secondary_slave" };
static const char* const k_descriptor_gamepads[GDOX_MAX_GAMEPADS] = { "pad1", "pad2" };
static const char* const k_gamepad_labels[GDOX_MAX_GAMEPADS] = { "pad1_labels", "pad2_labels" };
static const Descriptor_Key k_descriptor_gamepad_label = { NULL, NULL, DESCRIPTOR_TEXT, NULL, 0, 0 };
static const Descriptor_Key k_descriptor_gamepad_target = { NULL, NULL, DESCRIPTOR_GAMEPAD_TARGET, NULL, 0, 0 };

static const char* const k_descriptor_sections[] =
{
    "geardox", "game", "machine", "video", "sound", "network", "input", "keys", "pad1", "pad2", "pad1_labels",
    "pad2_labels", "dos", "env", "drives", "run", "config_sys", "autoexec"
};

static const int k_descriptor_key_count = (int)(sizeof(k_descriptor_keys) / sizeof(k_descriptor_keys[0]));
static const int k_descriptor_section_count = (int)(sizeof(k_descriptor_sections) / sizeof(k_descriptor_sections[0]));

static bool parse_number(const std::string& text, int* value)
{
    if (text.empty() || (text.size() > 9))
        return false;

    int result = 0;

    for (size_t i = 0; i < text.size(); i++)
    {
        if ((text[i] < '0') || (text[i] > '9'))
            return false;

        result = (result * 10) + (text[i] - '0');
    }

    *value = result;
    return true;
}

static int choice_index(const char* choices, const std::string& value)
{
    std::vector<std::string> list;
    split_string(choices, ',', &list);

    for (size_t i = 0; i < list.size(); i++)
    {
        if (list[i] == value)
            return (int)i;
    }

    return -1;
}

static bool in_choices(const char* choices, const std::string& value)
{
    return choice_index(choices, value) >= 0;
}

static void split_list(const std::string& text, std::vector<std::string>* items)
{
    std::vector<std::string> parts;
    split_string(text, ',', &parts);
    items->clear();

    for (size_t i = 0; i < parts.size(); i++)
    {
        std::string item = trim_chars(parts[i]);

        if (!item.empty())
            items->push_back(item);
    }
}

// C:\ for the root, or DOS names from it with \ or /: C:\GAMES\ORION. FREEDOS and TEMP are the system's
static bool check_dos_dir(const std::string& value, std::string* normalized)
{
    std::string text = path_back_slashes(to_upper_ascii(trim_chars(value)));

    if ((text.compare(0, 2, "C:") != 0) || ((text.size() > 2) && (text[2] != '\\')))
        return false;

    std::string result;
    std::vector<std::string> parts;
    split_string(text.substr(2), '\\', &parts, false);

    for (size_t p = 0; p < parts.size(); p++)
    {
        const std::string& part = parts[p];

        if (!dos_is_short_name(part, false))
            return false;

        // The folders either DOS keeps in the root of a game's disk, so a descriptor works on both
        if (result.empty() && ((part == k_dos_root_freedos) || (part == k_dos_root_temp) || (part == k_dos_root_dos) ||
            (part == k_dos_root_geardox)))
            return false;

        result += (result.empty() ? "" : "\\") + part;
    }

    if (result.size() > 48)
        return false;

    *normalized = "C:\\" + result;
    return true;
}

static bool is_gamepad_section(const std::string& section)
{
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (section == k_descriptor_gamepads[i])
            return true;
    }

    return false;
}

static bool is_gamepad_labels(const std::string& section)
{
    return (section == k_gamepad_labels[0]) || (section == k_gamepad_labels[1]);
}

static const Descriptor_Key* find_key(const std::string& section, const std::string& key)
{
    for (int i = 0; i < k_descriptor_key_count; i++)
    {
        if ((section == k_descriptor_keys[i].section) && (key == k_descriptor_keys[i].key))
            return &k_descriptor_keys[i];
    }

    if (is_gamepad_section(section) && (GamepadKeys::FindInput(key.c_str()) >= 0))
        return &k_descriptor_gamepad_target;

    if (is_gamepad_labels(section) && (GamepadKeys::FindInput(key.c_str()) >= 0))
        return &k_descriptor_gamepad_label;

    return NULL;
}

static bool is_section(const std::string& section)
{
    for (int i = 0; i < k_descriptor_section_count; i++)
    {
        if (section == k_descriptor_sections[i])
            return true;
    }

    return false;
}

static bool check_value(const Descriptor_Key& key, const std::string& value, std::string* normalized)
{
    std::string text = to_lower_ascii(value);
    int number = 0;
    *normalized = text;

    switch (key.type)
    {
        case DESCRIPTOR_TEXT:
        case DESCRIPTOR_PATH:
        case DESCRIPTOR_LIST:
            *normalized = value;
            return (key.type == DESCRIPTOR_TEXT) || !value.empty();
        case DESCRIPTOR_CHOICE:
            return in_choices(key.choices, text);
        case DESCRIPTOR_SCALE:
            if (in_choices("auto,height,stretch", text))
                return true;

            return parse_number(text, &number) && (number >= key.min) && (number <= key.max);
        case DESCRIPTOR_NUMBER:
            if (!parse_number(text, &number) || (number < key.min) || (number > key.max))
                return false;

            *normalized = int_to_string(number);
            return true;
        case DESCRIPTOR_MODEL:
            return find_machine_model(text.c_str()) >= 0;
        case DESCRIPTOR_CPU:
            for (int i = 0; parse_number(text, &number) && (i < GDOX_MACHINE_CPU_SPEED_COUNT); i++)
            {
                if (k_machine_cpu_speeds_mhz[i] == number)
                    return true;
            }

            return false;
        case DESCRIPTOR_RAM:
            for (int i = 0; parse_number(text, &number) && (i < GDOX_MACHINE_RAM_SIZE_COUNT); i++)
            {
                if (k_machine_ram_sizes_mb[i] == number)
                    return true;
            }

            return false;
        case DESCRIPTOR_SOUND:
            return find_sound_card(text.c_str()) >= 0;
        case DESCRIPTOR_VIDEO:
            return find_video_card(text.c_str()) >= 0;
        case DESCRIPTOR_MOUSE:
            return find_mouse_type(text.c_str()) >= 0;
        case DESCRIPTOR_JOYSTICK:
            return find_joystick_type(text.c_str()) >= 0;
        case DESCRIPTOR_KEYBOARD:
            for (int i = 0; i < k_keyboard_layout_count; i++)
            {
                if (text == k_keyboard_layouts[i].id)
                    return true;
            }

            return false;
        case DESCRIPTOR_CD_SPEED:
            return find_cdrom_speed(text.c_str()) >= 0;
        case DESCRIPTOR_FRAME:
        {
            if ((text == "auto") || (text == "none"))
                return true;

            char* end = NULL;
            long segment = strtol(text.c_str(), &end, 16);

            if ((text.size() != 4) || (end == NULL) || (*end != 0) || (segment < 0xC000) || (segment > 0xE000) ||
                ((segment & 0x3FF) != 0))
                return false;

            *normalized = to_upper_ascii(text);
            return true;
        }
        case DESCRIPTOR_DOS_DIR:
            return check_dos_dir(value, normalized);
        case DESCRIPTOR_GAMEPAD_TARGET:
            return GamepadKeys::FindTarget(text.c_str()) >= 0;
        case DESCRIPTOR_DOS_VERSION:
            return (text.size() == 4) && (text[0] >= '1') && (text[0] <= '9') && (text[1] == '.') &&
                (text[2] >= '0') && (text[2] <= '9') && (text[3] >= '0') && (text[3] <= '9');
        default:
            return false;
    }
}

GameDescriptor::GameDescriptor()
{
    Clear();
}

GameDescriptor::~GameDescriptor()
{
}

void GameDescriptor::Clear()
{
    m_path.clear();
    m_values.clear();
    m_env_order.clear();
    m_keys_order.clear();
    m_config_sys.clear();
    m_autoexec.clear();
    m_has_config_sys = false;
    m_has_autoexec = false;
    m_error.clear();
    m_error_line = 0;
    m_warnings.clear();
    Build();
}

bool GameDescriptor::Parse(const char* path, const char* text, size_t size)
{
    Clear();
    m_path = IsValidPointer(path) ? path : "";

    if (size > GDOX_GAME_DESCRIPTOR_MAX_SIZE)
        return Fail(0, "The descriptor is larger than %d KB", GDOX_GAME_DESCRIPTOR_MAX_SIZE / 1024);

    std::string data(text, size);

    if ((data.size() >= 3) && ((u8)data[0] == 0xEF) && ((u8)data[1] == 0xBB) && ((u8)data[2] == 0xBF))
        data.erase(0, 3);

    std::string section;
    std::vector<std::string> lines;
    int number = 0;
    split_string(data, '\n', &lines);

    for (size_t l = 0; l < lines.size(); l++)
    {
        std::string line = lines[l];
        number++;

        if (!line.empty() && (line[line.size() - 1] == '\r'))
            line.resize(line.size() - 1);

        std::string trimmed = trim_chars(line);

        if (!trimmed.empty() && (trimmed[0] == '[') && (trimmed[trimmed.size() - 1] == ']'))
        {
            section = to_lower_ascii(trim_chars(trimmed.substr(1, trimmed.size() - 2)));

            if (!is_section(section))
                Warn(number, "Unknown section [%s], ignored", section.c_str());
            else if (section == "config_sys")
                m_has_config_sys = true;
            else if (section == "autoexec")
                m_has_autoexec = true;

            continue;
        }

        if ((section == "config_sys") || (section == "autoexec"))
        {
            if (!trimmed.empty())
                (section == "config_sys" ? m_config_sys : m_autoexec).push_back(trimmed);

            continue;
        }

        if (trimmed.empty() || (trimmed[0] == ';') || (trimmed[0] == '#'))
            continue;

        if (!ParseLine(section, trimmed, number))
            return false;
    }

    if (!Has("geardox", "version"))
        return Fail(0, "No version in [geardox]: this isn't a Geardox game descriptor");

    int version = 0;
    parse_number(Get("geardox", "version"), &version);

    if (version > GDOX_GAME_DESCRIPTOR_VERSION)
        return Fail(0, "Made for a newer Geardox: descriptor version %d", version);

    Build();
    return true;
}

bool GameDescriptor::Load(const char* path)
{
    MediaFile* file = MediaFile::OpenFile(path);

    if (!IsValidPointer(file))
    {
        Clear();
        m_path = IsValidPointer(path) ? path : "";
        return Fail(0, "Unable to open %s", m_path.c_str());
    }

    s64 size = file->GetSize();

    if ((size < 0) || (size > GDOX_GAME_DESCRIPTOR_MAX_SIZE))
    {
        SafeDelete(file);
        Clear();
        m_path = path;
        return Fail(0, "The descriptor is larger than %d KB", GDOX_GAME_DESCRIPTOR_MAX_SIZE / 1024);
    }

    std::vector<char> data((size_t)size + 1, 0);
    bool read = (size == 0) || file->ReadAt(0, data.data(), (size_t)size);
    SafeDelete(file);

    if (!read)
    {
        Clear();
        m_path = path;
        return Fail(0, "Unable to read %s", path);
    }

    return Parse(path, data.data(), (size_t)size);
}

bool GameDescriptor::ParseLine(const std::string& section, const std::string& line, int number)
{
    size_t equals = line.find('=');

    if (equals == std::string::npos)
        return Fail(number, "Expected key = value");

    std::string key = to_lower_ascii(trim_chars(line.substr(0, equals)));
    std::string value = trim_chars(line.substr(equals + 1));

    if (section.empty())
        return Fail(number, "%s is outside of any section", key.c_str());

    if (!is_section(section))
        return true;

    if (section == "env")
    {
        std::string name = to_upper_ascii(key);

        if (name.empty() || (name.find_first_of(" \t=") != std::string::npos))
            return Fail(number, "Bad variable name in [env]");

        std::string id = "env." + name;

        if (m_values.count(id) != 0)
            return Fail(number, "%s is set twice in [env]", name.c_str());

        m_values[id] = value;
        m_env_order.push_back(name);
        return true;
    }

    if (section == "keys")
    {
        u16 usage = 0;
        GDOX_Key_Map_Entry entry;
        std::string error;

        if (!KeyMap::ParseEntry(key, value, &usage, &entry, &error))
        {
            Warn(number, "%s in [keys], ignored", error.c_str());
            return true;
        }

        std::string host = KeyMap::GetHostKeyName(usage);

        if (m_values.count("keys." + host) != 0)
            return Fail(number, "%s is set twice in [keys]", host.c_str());

        m_values["keys." + host] = KeyMap::FormatTargets(entry);
        m_keys_order.push_back(host);
        return true;
    }

    const Descriptor_Key* found = find_key(section, key);

    if (!IsValidPointer(found))
    {
        Warn(number, "Unknown key %s in [%s], ignored", key.c_str(), section.c_str());
        return true;
    }

    std::string id = section + "." + key;

    if (m_values.count(id) != 0)
        return Fail(number, "%s is set twice in [%s]", key.c_str(), section.c_str());

    std::string normalized;

    if (!check_value(*found, value, &normalized))
    {
        if (found->type == DESCRIPTOR_GAMEPAD_TARGET)
        {
            Warn(number, "Unknown key %s for %s in [%s], ignored", value.c_str(), key.c_str(), section.c_str());
            return true;
        }

        return Fail(number, "Bad value for %s in [%s]: %s%s", key.c_str(), section.c_str(), value.c_str(),
            found->type == DESCRIPTOR_DOS_DIR ? ", expected a folder of C: such as C:\\GAME" : "");
    }

    m_values[id] = normalized;
    return true;
}

void GameDescriptor::Merge(const GameDescriptor& overrides)
{
    for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
    {
        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        {
            int target = overrides.m_info.gamepads[pad].targets[i];

            if ((target >= 0) && (target != m_info.gamepads[pad].targets[i]))
                m_values.erase(std::string(k_gamepad_labels[pad]) + "." + k_gamepad_inputs[i].id);
        }
    }

    for (std::map<std::string, std::string>::const_iterator it = overrides.m_values.begin();
        it != overrides.m_values.end(); ++it)
    {
        if (it->first == "geardox.version")
            continue;

        if ((it->first.compare(0, 4, "env.") == 0) && (m_values.count(it->first) == 0))
            m_env_order.push_back(it->first.substr(4));

        if ((it->first.compare(0, 5, "keys.") == 0) && (m_values.count(it->first) == 0))
            m_keys_order.push_back(it->first.substr(5));

        m_values[it->first] = it->second;
    }

    if (overrides.m_has_config_sys)
    {
        m_config_sys = overrides.m_config_sys;
        m_has_config_sys = true;
    }

    if (overrides.m_has_autoexec)
    {
        m_autoexec = overrides.m_autoexec;
        m_has_autoexec = true;
    }

    Build();
}

bool GameDescriptor::Set(const char* section, const char* key, const char* value)
{
    const Descriptor_Key* found = find_key(section, key);
    std::string normalized;

    if (!IsValidPointer(found) || !check_value(*found, value, &normalized))
        return false;

    if ((found->type == DESCRIPTOR_GAMEPAD_TARGET) && (Get(section, key) != normalized))
        m_values.erase(std::string(section) + "_labels." + key);

    m_values[std::string(section) + "." + key] = normalized;
    Build();
    return true;
}

void GameDescriptor::SetKeys(const std::string& text)
{
    for (size_t i = 0; i < m_keys_order.size(); i++)
        m_values.erase("keys." + m_keys_order[i]);

    m_keys_order.clear();
    std::vector<std::string> lines;
    split_string(text, '\n', &lines);

    for (size_t l = 0; l < lines.size(); l++)
    {
        std::string line = trim_chars(lines[l]);
        size_t equals = line.find('=');
        u16 usage = 0;
        GDOX_Key_Map_Entry entry;
        std::string error;

        if ((equals == std::string::npos) ||
            !KeyMap::ParseEntry(line.substr(0, equals), line.substr(equals + 1), &usage, &entry, &error))
            continue;

        std::string host = KeyMap::GetHostKeyName(usage);

        if (m_values.count("keys." + host) == 0)
            m_keys_order.push_back(host);

        m_values["keys." + host] = KeyMap::FormatTargets(entry);
    }

    Build();
}

void GameDescriptor::Unset(const char* section, const char* key)
{
    if (is_gamepad_section(section))
        m_values.erase(std::string(section) + "_labels." + key);

    m_values.erase(std::string(section) + "." + key);
    Build();
}

void GameDescriptor::RemoveSection(const char* section)
{
    if (is_gamepad_section(section))
        RemoveSection((std::string(section) + "_labels").c_str());

    std::string prefix = std::string(section) + ".";
    std::map<std::string, std::string>::iterator it = m_values.lower_bound(prefix);

    while ((it != m_values.end()) && (it->first.compare(0, prefix.size(), prefix) == 0))
        m_values.erase(it++);

    if (strcmp(section, "env") == 0)
        m_env_order.clear();
    else if (strcmp(section, "keys") == 0)
        m_keys_order.clear();
    else if (strcmp(section, "config_sys") == 0)
    {
        m_config_sys.clear();
        m_has_config_sys = false;
    }
    else if (strcmp(section, "autoexec") == 0)
    {
        m_autoexec.clear();
        m_has_autoexec = false;
    }

    Build();
}

bool GameDescriptor::Has(const char* section, const char* key) const
{
    return m_values.count(std::string(section) + "." + key) != 0;
}

std::string GameDescriptor::Get(const char* section, const char* key) const
{
    std::map<std::string, std::string>::const_iterator it = m_values.find(std::string(section) + "." + key);
    return it == m_values.end() ? std::string() : it->second;
}

bool GameDescriptor::IsEmpty() const
{
    for (std::map<std::string, std::string>::const_iterator it = m_values.begin(); it != m_values.end(); ++it)
    {
        if (it->first != "geardox.version")
            return false;
    }

    return !m_has_config_sys && !m_has_autoexec;
}

std::string GameDescriptor::Write() const
{
    std::string out;
    std::string written;

    for (int s = 0; s < k_descriptor_section_count; s++)
    {
        std::string section = k_descriptor_sections[s];
        std::string body;

        if (section == "geardox")
            body += "version = " + int_to_string(GDOX_GAME_DESCRIPTOR_VERSION) + "\n";

        for (int k = 0; k < k_descriptor_key_count; k++)
        {
            const Descriptor_Key& key = k_descriptor_keys[k];

            if ((section != key.section) || ((section == "geardox") && (std::string(key.key) == "version")))
                continue;

            std::map<std::string, std::string>::const_iterator it = m_values.find(section + "." + key.key);

            if (it != m_values.end())
                body += std::string(key.key) + " = " + it->second + "\n";
        }

        if (section == "env")
        {
            for (size_t i = 0; i < m_env_order.size(); i++)
            {
                std::map<std::string, std::string>::const_iterator it = m_values.find("env." + m_env_order[i]);

                if (it != m_values.end())
                    body += m_env_order[i] + " = " + it->second + "\n";
            }
        }

        if (section == "keys")
        {
            for (size_t i = 0; i < m_keys_order.size(); i++)
            {
                std::map<std::string, std::string>::const_iterator it = m_values.find("keys." + m_keys_order[i]);

                if (it != m_values.end())
                    body += m_keys_order[i] + " = " + it->second + "\n";
            }
        }

        for (int i = 0; (is_gamepad_section(section) || is_gamepad_labels(section)) && (i < GDOX_GAMEPAD_INPUT_COUNT); i++)
        {
            std::map<std::string, std::string>::const_iterator it = m_values.find(section + "." + k_gamepad_inputs[i].id);

            if (it != m_values.end())
                body += std::string(k_gamepad_inputs[i].id) + " = " + it->second + "\n";
        }

        bool raw = (section == "config_sys") || (section == "autoexec");
        const std::vector<std::string>& lines = section == "config_sys" ? m_config_sys : m_autoexec;

        for (size_t i = 0; raw && (i < lines.size()); i++)
            body += lines[i] + "\n";

        if (body.empty() && !(raw && (section == "config_sys" ? m_has_config_sys : m_has_autoexec)))
            continue;

        out += (out.empty() ? "" : "\n") + std::string("[") + section + "]\n" + body;
    }

    return out;
}

bool GameDescriptor::WriteFile(const char* path) const
{
    std::string text = Write();
    return MediaFile::WriteFileAtomic(path, text.data(), text.size());
}

const char* GameDescriptor::GetError() const
{
    return m_error.c_str();
}

int GameDescriptor::GetErrorLine() const
{
    return m_error_line;
}

int GameDescriptor::GetWarningCount() const
{
    return (int)m_warnings.size();
}

const char* GameDescriptor::GetWarning(int index) const
{
    return (index >= 0) && (index < (int)m_warnings.size()) ? m_warnings[index].c_str() : "";
}

void GameDescriptor::GetMachineSettings(GDOX_Machine_Settings* settings) const
{
    clear_machine_settings(settings);
    int number = 0;
    int found = -1;

    if (Has("machine", "model"))
        settings->model = find_machine_model(Get("machine", "model").c_str());

    if (parse_number(Get("machine", "cpu_mhz"), &number))
        settings->cpu_mhz = number;

    if (Has("machine", "turbo"))
        settings->speed_mode = Get("machine", "turbo") == "on" ? 1 : 0;

    if (parse_number(Get("machine", "ram_mb"), &number))
        settings->ram_mb = number;

    if (Has("machine", "fpu"))
        settings->fpu = Get("machine", "fpu") == "none" ? 0 : 1;

    static const char* const floppy_keys[2] = { "floppy_a_type", "floppy_b_type" };

    for (int i = 0; i < 2; i++)
    {
        if (Has("machine", floppy_keys[i]))
            settings->floppy_type[i] = choice_index("360k,1200k,720k,1440k,2880k", Get("machine", floppy_keys[i])) + 1;
    }

    found = Has("machine", "video") ? find_video_card(Get("machine", "video").c_str()) : -1;

    if (found >= 0)
        settings->video_card = found;

    found = Has("sound", "card") ? find_sound_card(Get("sound", "card").c_str()) : -1;

    if (found >= 0)
        settings->sound_card = found;

    if (parse_number(Get("sound", "irq"), &number))
        settings->sound_irq = number;

    if (parse_number(Get("sound", "dma"), &number))
        settings->sound_dma = number;

    if (Has("sound", "mpu"))
        settings->mpu = Get("sound", "mpu") == "off" ? GDOX_MPU_OFF :
            Get("sound", "mpu") == "uart" ? GDOX_MPU_UART : GDOX_MPU_INTELLIGENT;

    if (Has("sound", "gus"))
        settings->gus = Get("sound", "gus") == "on" ? 1 : 0;

    if (Has("sound", "dss"))
        settings->dss = Get("sound", "dss") == "on" ? 1 : 0;

    if (Has("machine", "voodoo"))
        settings->voodoo = Get("machine", "voodoo") == "on" ? GDOX_VOODOO_1 :
            Get("machine", "voodoo") == "voodoo2" ? GDOX_VOODOO_2 :
            Get("machine", "voodoo") == "voodoo2_sli" ? GDOX_VOODOO_2_SLI : GDOX_VOODOO_NONE;

    if (Has("machine", "prefetch"))
        settings->prefetch = Get("machine", "prefetch") == "on" ? 1 : 0;

    if (Has("network", "card"))
        settings->network_card = Get("network", "card") == "ne2000" ? GDOX_NETWORK_CARD_NE2000 : GDOX_NETWORK_CARD_NONE;

    if (Has("network", "port"))
        settings->network_base = (int)strtol(Get("network", "port").c_str(), NULL, 16);

    if (parse_number(Get("network", "irq"), &number))
        settings->network_irq = number;

    static const char* const com_keys[2] = { "com1", "com2" };

    for (int i = 0; i < 2; i++)
    {
        if (Has("network", com_keys[i]))
            settings->com_link[i] = choice_index("none,null_modem,modem", Get("network", com_keys[i]));
    }

    found = Has("input", "mouse") ? find_mouse_type(Get("input", "mouse").c_str()) : -1;

    if (found >= 0)
        settings->mouse = found;

    found = Has("machine", "cdrom_speed") ? find_cdrom_speed(Get("machine", "cdrom_speed").c_str()) : -1;

    if (found >= 0)
        settings->cdrom_speed = found;

    found = Has("machine", "drive_timing") ? find_drive_timing(Get("machine", "drive_timing").c_str()) : -1;

    if (found >= 0)
        settings->drive_timing = found;

    if (Has("drives", "cdrom"))
        settings->cdrom = GDOX_CDROM_SECONDARY_MASTER;
}

const GDOX_Game_Info& GameDescriptor::GetInfo() const
{
    return m_info;
}

bool GameDescriptor::IsDescriptor(const char* path)
{
    return IsValidPointer(path) && ends_with_no_case(path, ".gdox");
}

const char* GameDescriptor::GetHardDiskKey(int id)
{
    return (id >= 0) && (id < GDOX_MAX_HARD_DISKS) ? k_descriptor_hard_disks[id] : NULL;
}

std::string GameDescriptor::GetGamepadLabel(int pad, int input, int target) const
{
    if ((pad < 0) || (pad >= GDOX_MAX_GAMEPADS) || (target <= GDOX_GAMEPAD_TARGET_NONE))
        return "";

    const GDOX_Gamepad_Game& game = m_info.gamepads[pad];
    std::string label;

    if ((input >= 0) && (input < GDOX_GAMEPAD_INPUT_COUNT) && (target == game.targets[input]))
        return Get(k_gamepad_labels[pad], k_gamepad_inputs[input].id);

    for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
    {
        if (game.targets[i] != target)
            continue;

        std::string action = Get(k_gamepad_labels[pad], k_gamepad_inputs[i].id);

        if (action.empty() || (!label.empty() && (action != label)))
            return "";

        label = action;
    }

    return label;
}

const char* GameDescriptor::GetGamepadSection(int pad)
{
    return (pad >= 0) && (pad < GDOX_MAX_GAMEPADS) ? k_descriptor_gamepads[pad] : NULL;
}

// JEMM makes EMS from extended memory, less the HMA, its DMA buffer, the UMBs and itself (JEMM Readme.txt §3), and
// the hole for an ISA or VL-Bus Cirrus card's linear buffer takes the RAM from its start to 16 MB. MS-DOS's EMM386
// leaves 1472K to 1488K less EMS free than RAM, measured with MEM, and MS-DOS's HIMEM stops at the hole. The smallest
// size of the model that leaves the game its EMS
int GameDescriptor::GetEMSRAM(int ems_kb, int model, int video_card, int system)
{
    int reserved_kb = system == GDOX_GAME_SYSTEM_MSDOS ? 1488 : 1024 + 512;
    model = (model >= 0) && (model < GDOX_MACHINE_COUNT) ? model : (int)k_machine_default_model;
    int video = machine_video_card(model, video_card);
    const u8* sizes = k_machine_profiles[model].ram_sizes_mb;
    int size = 0;

    while (sizes[size + 1] != 0)
    {
        int ram_kb = sizes[size] * 1024;
        int hole_kb = (int)(machine_memory_hole_start(model, video, (u32)sizes[size] * 1024 * 1024) / 1024);
        int usable_kb = hole_kb == 0 ? ram_kb : system == GDOX_GAME_SYSTEM_MSDOS ? hole_kb : ram_kb - (16 * 1024 - hole_kb);

        if (usable_kb - reserved_kb >= ems_kb)
            break;

        size++;
    }

    return sizes[size];
}

bool GameDescriptor::Fail(int line, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::string text = vformat_string(format, args);
    va_end(args);
    m_error_line = line;
    m_error = line > 0 ? "Line " + int_to_string(line) + ": " + text : text;
    m_values.clear();
    Build();
    return false;
}

void GameDescriptor::Warn(int line, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::string text = vformat_string(format, args);
    va_end(args);
    m_warnings.push_back("Line " + int_to_string(line) + ": " + text);
}

void GameDescriptor::Build()
{
    GDOX_Game_Info& info = m_info;
    int number = 0;

    info.name = Get("game", "name");

    if (info.name.empty() && !m_path.empty())
    {
        info.name = path_strip_extension(path_filename(m_path), ".gdox");
    }

    info.ems_kb = parse_number(Get("dos", "ems_kb"), &number) ? number : 0;
    info.memory = Has("dos", "memory") ? choice_index("none,xms,umb,ems", Get("dos", "memory")) :
        info.ems_kb > 0 ? (int)GDOX_GAME_MEMORY_EMS : (int)GDOX_GAME_MEMORY_XMS;

    std::string frame = Get("dos", "ems_frame");
    info.ems_frame = (frame.empty() || (frame == "auto")) ? -1 : frame == "none" ? 0 : (int)strtol(frame.c_str(), NULL, 16);
    info.files = parse_number(Get("dos", "files"), &number) ? number : 40;
    info.buffers = parse_number(Get("dos", "buffers"), &number) ? number : 20;
    info.dos_version = Get("dos", "version");
    info.system = Has("dos", "system") ? choice_index("freedos,msdos", Get("dos", "system")) : -1;
    info.system_hidden = Get("dos", "system_files") == "hidden";
    info.cache = Get("dos", "cache") == "on";
    info.keyboard = Get("dos", "keyboard");
    info.source = Get("game", "source");
    std::string folder = Get("game", "folder");
    info.folder = folder.size() > 3 ? folder.substr(3) : std::string();
    info.write_back = choice_index("folder,saves", Get("game", "write_back"));
    info.auto_save_state = choice_index("off,on", Get("game", "auto_save_state"));
    info.auto_load_state = choice_index("off,on", Get("game", "auto_load_state"));
    std::string scale = Get("video", "scale");
    info.scale_manual = parse_number(scale, &number) ? number : 1;
    info.scale = scale.empty() ? -1 : scale == "auto" ? 0 : scale == "height" ? 2 : scale == "stretch" ? 3 : 1;
    info.aspect_ratio = choice_index("1:1,4:3,16:9,16:10", Get("video", "aspect_ratio"));
    info.native_resolution = choice_index("off,on", Get("video", "native_resolution"));
    info.mouse_sensitivity = parse_number(Get("input", "mouse_sensitivity"), &number) ? number : -1;
    info.free_mb = parse_number(Get("game", "free_mb"), &number) ? number : 64;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
        info.hard_disks[i] = IsValidPointer(k_descriptor_hard_disks[i]) ? Get("drives", k_descriptor_hard_disks[i]) : "";

    split_list(Get("drives", "floppy_a"), &info.floppies[0]);
    split_list(Get("drives", "floppy_b"), &info.floppies[1]);
    split_list(Get("drives", "cdrom"), &info.cds);
    info.cdrom_label = Get("drives", "cdrom_label");
    split_list(Get("drives", "leave_out"), &info.leave_out);
    info.exe = Get("run", "exe");
    info.voodoo_exe = Get("run", "voodoo_exe");
    info.args = Get("run", "args");
    info.voodoo_args = Get("run", "voodoo_args");
    info.program = Get("run", "program") == "voodoo" ? GDOX_GAME_PROGRAM_VOODOO : GDOX_GAME_PROGRAM_GAME;
    info.cwd = Get("run", "cwd");
    info.setup_exe = Get("run", "setup_exe");
    info.setup_args = Get("run", "setup_args");
    info.exit = Has("run", "on_exit") ? choice_index("prompt,poweroff,quit", Get("run", "on_exit")) :
        (int)GDOX_GAME_EXIT_PROMPT;
    info.boot_floppy = Get("run", "boot") == "a";
    info.joystick = Has("input", "joystick") ? find_joystick_type(Get("input", "joystick").c_str()) : -1;
    info.cga_output = Has("machine", "cga_output") ? find_cga_output(Get("machine", "cga_output").c_str()) : -1;

    info.midi = -1;

    for (int i = 0; Has("sound", "midi") && (i < GDOX_MIDI_SYNTH_COUNT); i++)
    {
        if (Get("sound", "midi") == k_midi_synths[i].id)
            info.midi = i;
    }

    info.midi_out = -1;

    for (int i = 0; Has("sound", "midi_out") && (i < GDOX_MIDI_OUT_NONE); i++)
    {
        if (Get("sound", "midi_out") == k_midi_outs[i].id)
            info.midi_out = i;
    }

    info.midi_port = Get("sound", "midi_port");
    info.mt32_rom_dir = Get("sound", "mt32_rom_dir");
    info.gm_soundfont_file = Get("sound", "gm_soundfont_file");
    info.mt32_model = -1;

    for (int i = 0; Has("sound", "mt32_model") && (i < GDOX_MT32_MODEL_COUNT); i++)
    {
        if (Get("sound", "mt32_model") == k_mt32_models[i].id)
            info.mt32_model = i;
    }

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
    {
        const char* mute = k_audio_levels[i].mute_key;
        info.volumes[i] = parse_number(Get("sound", k_audio_levels[i].volume_key), &number) ? number : -1;
        info.mutes[i] = (IsValidPointer(mute) && Has("sound", mute)) ? (Get("sound", mute) == "on" ? 1 : 0) : -1;
    }

    for (int p = 0; p < GDOX_MAX_GAMEPADS; p++)
    {
        GDOX_Gamepad_Game& gamepad = info.gamepads[p];
        const char* section = k_descriptor_gamepads[p];
        GamepadKeys::ClearGame(&gamepad);

        gamepad.mouse_speed = parse_number(Get(section, "mouse_speed"), &number) ? number : -1;
        gamepad.mouse_dead_zone = parse_number(Get(section, "mouse_dead_zone"), &number) ? number : -1;

        if (Has(section, "use"))
            gamepad.use = GamepadKeys::FindUse(Get(section, "use").c_str());

        if (Has(section, "mouse"))
            gamepad.mouse = GamepadKeys::FindMouse(Get(section, "mouse").c_str());

        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        {
            if (Has(section, k_gamepad_inputs[i].id))
                gamepad.targets[i] = GamepadKeys::FindTarget(Get(section, k_gamepad_inputs[i].id).c_str());
        }
    }

    info.env.clear();

    for (size_t i = 0; i < m_env_order.size(); i++)
    {
        GDOX_Game_Env env;
        env.name = m_env_order[i];
        env.value = Get("env", m_env_order[i].c_str());
        info.env.push_back(env);
    }

    info.keys.clear();

    for (size_t i = 0; i < m_keys_order.size(); i++)
        info.keys += m_keys_order[i] + " = " + Get("keys", m_keys_order[i].c_str()) + "\n";

    info.config_sys = m_config_sys;
    info.autoexec = m_autoexec;
}
