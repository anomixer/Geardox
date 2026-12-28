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

#define EMU_GAME_IMPORT
#include "emu_game.h"

#include <algorithm>
#include <map>
#include <SDL3/SDL.h>
#include "emu.h"
#include "config.h"
#include "utils.h"
#include "emu_dos.h"
#include "gamepad.h"
#include "ogl_renderer.h"
#include "emu_floppy.h"
#include "emu_hard_disk.h"
#include "emu_dev.h"
#include "emu_synth.h"
#include "gui_floppy.h"
#include "gui_notifications.h"
#include "media/media_file.h"
#include "drive/floppy_disk.h"
#include "drive/folder_disk.h"

struct Save_Report
{
    std::string name;
    std::string folder;
    FolderDisk_Result result;
    std::vector<std::string> waiting;
};

static GameDisk disk;
static int target = GDOX_GAME_TARGET_GAME;
static bool auto_state_session = false;
static config_Machine game_machine;
static config_Machine base_machine;
static int game_joystick = -1;
static int base_joystick = -1;
static int game_midi = -1;
static int base_midi = -1;
static int game_cga_output = -1;
static int base_cga_output = -1;
static int game_midi_out = -1;
static int base_midi_out = -1;
static std::string game_midi_port;
static std::string base_midi_port;
static int game_mt32_model = -1;
static int base_mt32_model = -1;
static int game_volumes[GDOX_AUDIO_LEVEL_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static int base_volumes[GDOX_AUDIO_LEVEL_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static int game_mutes[GDOX_AUDIO_LEVEL_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static int base_mutes[GDOX_AUDIO_LEVEL_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static bool preparing = false;
static bool prepared = false;
static GDOX_Machine_Config prepare_config;
static GDOX_Boot_Device saved_boot_device = GDOX_BOOT_DEVICE_AUTO;
static std::string error_text;
static std::string saves_path;
static std::map<std::string, Save_Report> save_reports;
static std::string last_report;
static const FolderDisk_Result k_no_result = FolderDisk_Result();
static const int k_max_descriptor_warnings = 4;
static bool game_cdrom = false;
static std::string floppy_lists[2];
static std::string cdrom_list;
static bool cdrom_loaded = false;
static GameDisk_Found current_found;
static std::vector<std::pair<std::string, std::string> > game_keys;
static const char k_empty_overrides[] = "[geardox]\nversion = 1\n";
static const char* const k_voodoos[GDOX_VOODOO_COUNT] = { "off", "on", "voodoo2", "voodoo2_sli" };
static const char* const k_game_keys[][2] = {
    { "machine", "model" }, { "machine", "cpu_mhz" }, { "machine", "turbo" }, { "machine", "ram_mb" },
    { "machine", "fpu" }, { "machine", "floppy_a_type" }, { "machine", "floppy_b_type" },
    { "machine", "cdrom_speed" }, { "machine", "drive_timing" }, { "machine", "video" }, { "machine", "cga_output" },
    { "machine", "voodoo" }, { "machine", "prefetch" }, { "network", "card" }, { "network", "port" },
    { "network", "irq" }, { "network", "com1" }, { "network", "com2" },
    { "sound", "card" }, { "sound", "irq" }, { "sound", "dma" }, { "sound", "mpu" }, { "sound", "gus" },
    { "sound", "dss" }, { "sound", "midi" }, { "sound", "midi_out" }, { "sound", "midi_port" }, { "sound", "mt32_model" },
    { "input", "mouse" }, { "input", "joystick" } };

static bool is_cdrom_replaced(void);
static const std::vector<std::pair<std::string, std::string> >& get_game_keys(void);
static bool same_overrides(const GameDescriptor& a, const GameDescriptor& b);
static void notify_saved(void);
static void notify_shadowed(void);
static void notify_descriptor_warnings(const GameDescriptor& descriptor, const char* path, const char* title);
static void overlay_settings(config_Machine* machine, const GDOX_Machine_Settings& game);
static void update_machines(void);
static void apply_game_settings(void);
static std::string write_list(const std::vector<std::string>& paths, const char* name);
static std::string absolute_path(const std::string& path);
static std::string relative_path(const std::string& path, const std::string& folder);
static std::string descriptor_media_path(const std::string& path, const std::string& folder);
static void save_descriptor_paths(GameDescriptor& out, const std::string& folder, bool image);
static void merge_write_backs(FolderDisk_Result* merged, std::vector<std::string>* waiting);
static void notify_write_back(const FolderDisk_Result& result);
static void keep_report(const FolderDisk_Result& result, const std::vector<std::string>& waiting);
static const Save_Report* find_report(void);
static void notify_message(const GameDisk_Message& message, std::string& recognition);

bool emu_game_find(const char* path, std::vector<GameDisk_Found>* found)
{
    GameDisk::SetDatabaseEnabled(config_game.database);
    return GameDisk::Find(path, found);
}

bool emu_game_open(const GameDisk_Found& found, int game_target, int program)
{
    error_text.clear();

    if (preparing || !emu_game_close())
        return false;

    if (emu_is_powered_on())
        emu_power_off();

    if (!disk.Open(found, emu_get_save_folder(Save_Folder_Games, NULL).c_str(), config_temp_path, true,
        config_game.write_back == 0, emu_dos_get_msdos_path().c_str(), emu_dos_get_ultrasnd_path().c_str(),
        emu_dos_get_glide_path(GDOX_VOODOO_1).c_str(), emu_get_save_folder(Save_Folder_Disks, NULL).c_str(),
        emu_dev_get_session().no_write_back, emu_dos_get_glide_path(GDOX_VOODOO_2).c_str()))
    {
        error_text = disk.GetError();
        disk.Close();
        return false;
    }

    disk.SetKeyboardLayout(config_input.keyboard_layout.c_str());
    disk.SetProgram(program);
    emu_game_apply_exit();
    current_found = found;
    target = CLAMP(game_target, 0, GDOX_GAME_TARGET_COUNT - 1);
    saved_boot_device = emu_get_core()->GetBootDevice();
    update_machines();
    apply_game_settings();
    prepare_config = emu_get_core()->GetPendingMachineConfig();
    preparing = true;
    prepared = false;
    emu_load_game_async();
    return true;
}

void emu_game_prepare_thread(void)
{
    prepared = disk.Prepare(prepare_config);
    cdrom_list.clear();
    cdrom_loaded = false;

    for (int drive = 0; drive < 2; drive++)
        floppy_lists[drive].clear();

    if (!prepared)
        return;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        const char* path = disk.GetHardDisk(i);

        if ((path[0] != 0) && emu_hard_disk_is_image(path))
            emu_hard_disk_prepare_image(i, path, false, disk.GetWorkingPath(i).c_str());
    }

    for (int drive = 0; drive < 2; drive++)
    {
        const std::vector<std::string>& floppies = disk.GetFloppies(drive);

        if (floppies.empty())
            continue;

        floppy_lists[drive] = floppies.size() > 1 ? write_list(floppies, drive == 0 ? "a.m3u" : "b.m3u") : floppies[0];
        emu_floppy_prepare(drive, floppy_lists[drive].c_str());
    }

    const std::vector<std::string>& cds = disk.GetCdRoms();

    if (cds.empty())
        return;

    cdrom_list = cds.size() > 1 ? write_list(cds, "cd.m3u") : std::string();
    cdrom_loaded = emu_get_core()->LoadMedia(cds[0].c_str(), disk.GetCdRomLabel());
}

bool emu_game_start(bool auto_state, std::string& summary)
{
    preparing = false;
    auto_state_session = auto_state;
    GeardoxCore* core = emu_get_core();

    if (!prepared)
    {
        const FolderDisk_Result& recovery = disk.GetRecovery();
        error_text = disk.GetError();

        if (recovery.kept && !recovery.done)
        {
            keep_report(recovery, std::vector<std::string>(1, recovery.data));
            error_text += "\n\nGame > Last Save Report can discard them.";
        }

        disk.Close();
        core->ClearGameSettings();
        emu_update_joystick_type();
        emu_update_cga_output();
        return false;
    }

    bool saved = true;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
        saved = emu_hard_disk_save_changes(i) && saved;

    for (int i = 0; saved && (i < GDOX_MAX_HARD_DISKS); i++)
        saved = emu_hard_disk_detach(i);

    if (!saved)
    {
        error_text = "Unable to save the hard disk changes. The disks stay attached until they are saved.";
        disk.Close();
        core->ClearGameSettings();
        emu_update_joystick_type();
        emu_update_cga_output();
        emu_floppy_clear_prepared();

        if (cdrom_loaded)
            emu_eject_media();

        return false;
    }

    if (disk.IsImage() ? !emu_hard_disk_attach_prepared_image(0, true) : !emu_hard_disk_attach_game(0, disk.TakeDisk()))
    {
        error_text = std::string("Unable to attach the game's disk ") + disk.GetSourcePath();
        disk.Close();
        core->ClearGameSettings();
        emu_floppy_clear_prepared();

        if (cdrom_loaded)
            emu_eject_media();

        return false;
    }

    for (int i = 1; i < GDOX_MAX_HARD_DISKS; i++)
    {
        FolderDisk* folder = disk.TakeHardDisk(i);
        bool attached = IsValidPointer(folder) ? emu_hard_disk_attach_game(i, folder) :
            ((disk.GetHardDisk(i)[0] == 0) || emu_hard_disk_attach_prepared_image(i, true));

        if (!attached)
            gui_notify(gui_NotificationWarning, ICON_MD_STORAGE, "Unable to attach the game's hard disk", disk.GetHardDisk(i));
    }

    for (int drive = 0; drive < 2; drive++)
    {
        if (floppy_lists[drive].empty())
            continue;

        if (!emu_floppy_insert_game(drive, floppy_lists[drive].c_str(), disk.IsWritingToSaves()))
            gui_notify(gui_NotificationWarning, ICON_MD_SAVE, "Unable to insert the game's floppy",
                floppy_lists[drive].c_str());
    }

    const std::vector<std::string>& cds = disk.GetCdRoms();

    if (!cds.empty())
    {
        bool floppies = false;

        if (!cdrom_list.empty())
        {
            if (emu_cdrom_playlist_load(cdrom_list.c_str(), &floppies) && cdrom_loaded)
                emu_cdrom_playlist_select(cds[0].c_str());
        }
        else if (!emu_cdrom_playlist_select(cds[0].c_str()))
            emu_cdrom_playlist_clear();

        game_cdrom = cdrom_loaded;

        if (!game_cdrom)
            gui_notify(gui_NotificationWarning, ICON_MD_ALBUM, "Unable to load the game's disc", cds[0].c_str());
    }

    core->SetGameTarget(target);

    if (target == GDOX_GAME_TARGET_DEBUG)
    {
        const GDOX_Game_Info& info = disk.GetDescriptor().GetInfo();
        bool voodoo = disk.UsesVoodooExe();
        emu_dev_prepare_run(voodoo ? info.voodoo_exe.c_str() : info.exe.c_str(),
            voodoo ? info.voodoo_args.c_str() : info.args.c_str());
    }

    core->SetBootDevice(disk.GetDescriptor().GetInfo().boot_floppy ? GDOX_BOOT_DEVICE_FLOPPY_0 : GDOX_BOOT_DEVICE_HARD_DISK);
    emu_update_joystick_type();
    emu_update_cga_output();
    emu_audio_update_levels();
    config_push_recent_game(disk.GetDescriptorPath());

    if (disk.GetRecovery().done || disk.GetRecovery().refused)
        keep_report(disk.GetRecovery(), std::vector<std::string>());

    std::vector<GameDisk_Message> messages;
    disk.GetMessages(&messages);

    std::string recognition;
    for (size_t i = 0; i < messages.size(); i++)
        notify_message(messages[i], recognition);

    notify_descriptor_warnings(disk.GetDescriptor(), disk.GetDescriptorPath(), "Part of the game descriptor was ignored");
    notify_descriptor_warnings(disk.GetOverrides(), disk.GetSettingsPath(), "Part of the game's saved settings was ignored");
    notify_shadowed();
    emu_set_native_resolution(config_video.native_resolution);
    std::string shader = disk.GetDescriptor().Get("video", "shader");

    if (!shader.empty() && !ogl_renderer_set_game_shader(shader.c_str()))
        gui_notify(gui_NotificationWarning, ICON_MD_TUNE, "Unable to load the game's shader", shader.c_str());

    emu_synth_update_game();
    Log("Game: %s, %s", disk.GetName(), disk.GetFolder());
    if (!emu_power_on(true))
        return false;

    const GDOX_Machine_Config& machine = core->GetMachineConfig();
    summary = format_string(ICON_MD_MEMORY "  %s, %u MB RAM", k_machine_profiles[machine.model].name,
        (unsigned)(machine.ram_size / (1024 * 1024)));
    if (!recognition.empty())
        summary += "\n" ICON_MD_CHECK "  " + recognition;

    bool mapped = false;
    bool connected = false;
    for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
    {
        if (gamepad_has_automatic_mapping(pad))
        {
            mapped = true;
            if (IsValidPointer(gamepad_controller[pad]))
                connected = true;
        }
    }

    if (mapped)
        summary += connected ? "\n" ICON_MD_GAMEPAD "  Automatic gamepad mapping active" :
            "\n" ICON_MD_GAMEPAD "  Automatic gamepad mapping available";

    return true;
}

bool emu_game_close(bool force)
{
    if (preparing)
        return false;

    if (!disk.IsOpen())
        return true;

    GeardoxCore* core = emu_get_core();

    for (int i = 0; !force && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        if (!emu_hard_disk_save_changes(i))
        {
            error_text = "Unable to save the hard disk changes. The disks stay attached until they are saved.";
            return false;
        }
    }

    for (int drive = 0; !force && (drive < config_floppy_drives); drive++)
    {
        if (emu_floppy_is_game_disk(drive) && core->GetFloppy(drive)->IsDirty() && !emu_floppy_save(drive))
        {
            error_text = format_string("Unable to save changes in floppy drive %d. The game is still open.", drive + 1);

            if (!emu_dev_get_session().headless)
                gui_floppy_open_save_error(drive);

            return false;
        }
    }

    gamepad_release_keys();
    emu_clear_state_machine();

    if (emu_is_powered_on())
    {
        int setting = emu_game_get_info().auto_save_state;
        bool save = setting < 0 ? config_game.auto_save_state : setting != 0;
        if (auto_state_session && save && target == GDOX_GAME_TARGET_GAME &&
            emu_frame_counter > 0 && !emu_is_state_pending() && !emu_save_state_slot(0))
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GDOX_TITLE, "Unable to save auto state", NULL);

        emu_power_off();
    }

    if (!force)
        emu_hard_disk_apply_detached_game_disks();

    auto_state_session = false;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        Emu_HardDiskInfo info;
        emu_hard_disk_get_info(i, &info);

        if (!info.game)
            continue;

        if (!(force ? core->DetachHardDisk(i, true) : emu_hard_disk_detach(i)))
            return false;
    }

    for (int drive = 0; drive < config_floppy_drives; drive++)
    {
        if (emu_floppy_is_game_disk(drive) && !emu_floppy_eject(drive, false) && !force)
            return false;
    }

    if (game_cdrom && !is_cdrom_replaced())
    {
        emu_eject_media();
        emu_cdrom_playlist_clear();
    }

    game_cdrom = false;

    FolderDisk_Result merged;
    std::vector<std::string> waiting;
    merge_write_backs(&merged, &waiting);
    notify_write_back(merged);
    disk.Close();
    emu_set_native_resolution(config_video.native_resolution);
    ogl_renderer_clear_game_shader();

    core->ClearGameSettings();
    core->SetGameTarget(-1);
    core->SetBootDevice(saved_boot_device);
    game_joystick = -1;
    game_cga_output = -1;
    game_midi = -1;
    game_midi_out = -1;
    game_midi_port.clear();
    game_mt32_model = -1;
    emu_synth_update_game();

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
    {
        game_volumes[i] = -1;
        game_mutes[i] = -1;
    }

    emu_update_joystick_type();
    emu_update_cga_output();
    emu_audio_update_levels();
    emu_apply_machine_settings();
    return true;
}

bool emu_game_is_open(void)
{
    return disk.IsOpen();
}

const GDOX_Game_Info& emu_game_get_info(void)
{
    return disk.GetDescriptor().GetInfo();
}

int emu_game_get_aspect_ratio(void)
{
    int ratio = emu_game_get_info().aspect_ratio;
    return config_debug.debug ? config_debug.ratio : ratio < 0 ? config_video.ratio : ratio;
}

const char* emu_game_get_name(void)
{
    return disk.IsOpen() ? disk.GetName() : "";
}

const char* emu_game_get_error(void)
{
    return error_text.c_str();
}

void emu_game_set_target(int game_target)
{
    if (!emu_game_is_open())
        return;

    target = CLAMP(game_target, 0, GDOX_GAME_TARGET_COUNT - 1);
    emu_get_core()->SetGameTarget(target);

    if (emu_is_powered_on())
        emu_reset();
    else
        emu_power_on();
}

int emu_game_get_target(void)
{
    return target;
}

bool emu_game_update(void)
{
    GeardoxCore* core = emu_get_core();

    if (!core->IsPowerOffRequested())
        return false;

    core->AcknowledgePowerOff();

    if (emu_game_is_open())
    {
        bool quit = disk.GetExit() == GDOX_GAME_EXIT_QUIT;
        auto_state_session = false;
        gui_notify(gui_NotificationInfo, ICON_MD_POWER_SETTINGS_NEW, "The game powered the machine off", disk.GetName(), "power");
        if (!emu_game_close())
            return true;

        if (quit)
        {
            SDL_Event event;
            SDL_zero(event);
            event.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&event);
        }

        return true;
    }

    emu_power_off();
    gui_notify(gui_NotificationInfo, ICON_MD_POWER_SETTINGS_NEW, "Powered off by software", NULL, "power");
    return true;
}

config_Machine* emu_game_get_machine(void)
{
    return emu_game_is_open() ? &game_machine : &config_machine;
}

const config_Machine* emu_game_get_base_machine(void)
{
    return emu_game_is_open() ? &base_machine : &config_machine;
}

static bool ignore_database_gamepads(void)
{
    return disk.IsFromDatabase() && !config_input.automatic_gamepad_mapping;
}

int emu_game_get_source(const char* section, const char* key)
{
    if (!emu_game_is_open())
        return Emu_Game_Source_User;

    if (disk.GetOverrides().Has(section, key))
        return Emu_Game_Source_Change;

    if (ignore_database_gamepads() && (strcmp(section, "pad1") == 0 || strcmp(section, "pad2") == 0))
        return Emu_Game_Source_User;

    return disk.GetBase().Has(section, key) ? Emu_Game_Source_Descriptor : Emu_Game_Source_User;
}

bool emu_game_is_from_database(void)
{
    return emu_game_is_open() && disk.IsFromDatabase();
}

// Machine menu changes during a game go to its overrides: only what differs from the descriptor over the user's
void emu_game_apply_machine(void)
{
    if (!emu_game_is_open())
        return;

    GameDescriptor before = disk.GetOverrides();
    GameDescriptor overrides = before;
    const std::vector<std::pair<std::string, std::string> >& keys = get_game_keys();

    if (overrides.IsEmpty())
        overrides.Parse("", k_empty_overrides, sizeof(k_empty_overrides) - 1);

    for (size_t i = 0; i < keys.size(); i++)
        overrides.Unset(keys[i].first.c_str(), keys[i].second.c_str());

    const config_Machine& m = game_machine;
    const config_Machine& b = base_machine;
    static const char* const k_floppy_types[GDOX_FLOPPY_TYPE_COUNT] = { "", "360k", "1200k", "720k", "1440k", "2880k" };
    static const char* const k_floppy_keys[2] = { "floppy_a_type", "floppy_b_type" };

    if ((m.model != b.model) && (m.model >= 0))
        overrides.Set("machine", "model", k_machine_profiles[m.model].key);

    if ((m.cpu_mhz != b.cpu_mhz) && (m.cpu_mhz > 0))
        overrides.Set("machine", "cpu_mhz", std::to_string(m.cpu_mhz).c_str());

    if (m.ram_mb != b.ram_mb)
        overrides.Set("machine", "ram_mb", std::to_string(m.ram_mb).c_str());

    if ((m.fpu != 0) != (b.fpu != 0))
        overrides.Set("machine", "fpu", m.fpu != 0 ? "80387" : "none");

    for (int i = 0; i < 2; i++)
    {
        if ((m.floppy_type[i] != b.floppy_type[i]) && (m.floppy_type[i] > 0) && (m.floppy_type[i] < GDOX_FLOPPY_TYPE_COUNT))
            overrides.Set("machine", k_floppy_keys[i], k_floppy_types[m.floppy_type[i]]);
    }

    if ((m.video_card != b.video_card) && (m.video_card >= 0))
        overrides.Set("machine", "video", k_video_cards[m.video_card].id);

    if (m.turbo != b.turbo)
        overrides.Set("machine", "turbo", m.turbo ? "on" : "off");

    if (m.sound_card != b.sound_card)
        overrides.Set("sound", "card", k_sound_cards[m.sound_card].id);

    if (m.sound_irq != b.sound_irq)
        overrides.Set("sound", "irq", std::to_string(m.sound_irq).c_str());

    if (m.sound_dma != b.sound_dma)
        overrides.Set("sound", "dma", std::to_string(m.sound_dma).c_str());

    if (m.mpu != b.mpu)
        overrides.Set("sound", "mpu", m.mpu == GDOX_MPU_INTELLIGENT ? "on" : m.mpu == GDOX_MPU_UART ? "uart" : "off");

    if (m.gus != b.gus)
        overrides.Set("sound", "gus", m.gus ? "on" : "off");

    if (m.dss != b.dss)
        overrides.Set("sound", "dss", m.dss ? "on" : "off");

    if (m.voodoo != b.voodoo)
        overrides.Set("machine", "voodoo", k_voodoos[m.voodoo]);

    if (m.prefetch != b.prefetch)
        overrides.Set("machine", "prefetch", m.prefetch ? "on" : "off");

    if (m.network_card != b.network_card)
        overrides.Set("network", "card", m.network_card == GDOX_NETWORK_CARD_NE2000 ? "ne2000" : "none");

    if ((m.network_base != b.network_base) && (find_network_base(m.network_base) >= 0))
    {
        char port[8];
        snprintf(port, sizeof(port), "%X", m.network_base);
        overrides.Set("network", "port", port);
    }

    if ((m.network_irq != b.network_irq) && (find_network_irq(m.network_irq) >= 0))
        overrides.Set("network", "irq", std::to_string(m.network_irq).c_str());

    static const char* const k_links[SERIAL_LINK_KIND_COUNT] = { "none", "null_modem", "modem" };
    static const char* const k_com_keys[2] = { "com1", "com2" };

    for (int i = 0; i < 2; i++)
    {
        if ((m.com_link[i] != b.com_link[i]) && (m.com_link[i] >= 0) && (m.com_link[i] < SERIAL_LINK_KIND_COUNT))
            overrides.Set("network", k_com_keys[i], k_links[m.com_link[i]]);
    }

    if (m.mouse != b.mouse)
        overrides.Set("input", "mouse", k_mice[m.mouse].id);

    if ((game_joystick != base_joystick) && (game_joystick >= 0))
        overrides.Set("input", "joystick", k_joysticks[game_joystick].id);

    if ((game_cga_output != base_cga_output) && (game_cga_output >= 0))
        overrides.Set("machine", "cga_output", k_cga_outputs[game_cga_output].id);

    if ((game_midi != base_midi) && (game_midi >= 0))
        overrides.Set("sound", "midi", k_midi_synths[game_midi].id);

    if ((game_midi_out != base_midi_out) && (game_midi_out >= 0))
        overrides.Set("sound", "midi_out", k_midi_outs[game_midi_out].id);

    if (game_midi_port != base_midi_port)
        overrides.Set("sound", "midi_port", game_midi_port.c_str());

    if ((game_mt32_model != base_mt32_model) && (game_mt32_model >= 0))
        overrides.Set("sound", "mt32_model", k_mt32_models[game_mt32_model].id);

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
    {
        if ((game_volumes[i] != base_volumes[i]) && (game_volumes[i] >= 0))
            overrides.Set("sound", k_audio_levels[i].volume_key, std::to_string(game_volumes[i]).c_str());

        if ((game_mutes[i] != base_mutes[i]) && (game_mutes[i] >= 0) && IsValidPointer(k_audio_levels[i].mute_key))
            overrides.Set("sound", k_audio_levels[i].mute_key, game_mutes[i] == 1 ? "on" : "off");
    }

    if (m.cdrom_speed != b.cdrom_speed)
        overrides.Set("machine", "cdrom_speed", k_cdrom_speeds[m.cdrom_speed].id);

    if ((m.drive_timing != b.drive_timing) && (m.drive_timing >= 0))
        overrides.Set("machine", "drive_timing", k_drive_timings[m.drive_timing].id);

    if (!same_overrides(before, overrides))
    {
        if (disk.SaveOverrides(overrides))
            notify_saved();
        else
            gui_notify(gui_NotificationError, NULL, "Unable to save the game's settings", disk.GetError());
    }

    apply_game_settings();
    emu_update_joystick_type();
    emu_update_cga_output();
}

int emu_game_get_joystick(void)
{
    return emu_game_is_open() ? game_joystick : -1;
}

int emu_game_get_base_joystick(void)
{
    return emu_game_is_open() ? base_joystick : -1;
}

void emu_game_set_joystick(int joystick)
{
    if (!emu_game_is_open())
        return;

    game_joystick = joystick;
    emu_game_apply_machine();
}

const GDOX_Gamepad_Game* emu_game_get_gamepad(int pad)
{
    if (!emu_game_is_open() || (pad < 0) || (pad >= GDOX_MAX_GAMEPADS))
        return NULL;

    const GameDescriptor& effective = ignore_database_gamepads() ? disk.GetOverrides() : disk.GetDescriptor();
    return &effective.GetInfo().gamepads[pad];
}

const GDOX_Gamepad_Game* emu_game_get_base_gamepad(int pad)
{
    if (!emu_game_is_open() || ignore_database_gamepads() || (pad < 0) || (pad >= GDOX_MAX_GAMEPADS))
        return NULL;

    return &disk.GetBase().GetInfo().gamepads[pad];
}

void emu_game_set_gamepad(int pad, const char* key, const char* value)
{
    if (!emu_game_is_open() || (pad < 0) || (pad >= GDOX_MAX_GAMEPADS))
        return;

    const char* section = GameDescriptor::GetGamepadSection(pad);
    GameDescriptor overrides = disk.GetOverrides();

    if (overrides.IsEmpty())
        overrides.Parse("", k_empty_overrides, sizeof(k_empty_overrides) - 1);

    if (!IsValidPointer(key))
    {
        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
            overrides.Unset(section, k_gamepad_inputs[i].id);
    }
    else if (!IsValidPointer(value) || (!disk.IsFromDatabase() && disk.GetBase().Get(section, key) == value))
        overrides.Unset(section, key);
    else if (!overrides.Set(section, key, value))
        return;

    if (same_overrides(disk.GetOverrides(), overrides))
        return;

    if (disk.SaveOverrides(overrides))
        notify_saved();
    else
        gui_notify(gui_NotificationError, NULL, "Unable to save the game's settings", disk.GetError());
}

int emu_game_get_cga_output(void)
{
    return emu_game_is_open() ? game_cga_output : -1;
}

int emu_game_get_base_cga_output(void)
{
    return emu_game_is_open() ? base_cga_output : -1;
}

void emu_game_set_cga_output(int output)
{
    if (!emu_game_is_open())
        return;

    game_cga_output = output;
    emu_game_apply_machine();
}

int emu_game_get_midi(void)
{
    return emu_game_is_open() ? game_midi : -1;
}

int emu_game_get_base_midi(void)
{
    return emu_game_is_open() ? base_midi : -1;
}

void emu_game_set_midi(int synth)
{
    if (!emu_game_is_open())
        return;

    game_midi = synth;
    emu_game_apply_machine();
}

int emu_game_get_midi_out(void)
{
    return emu_game_is_open() ? game_midi_out : -1;
}

int emu_game_get_base_midi_out(void)
{
    return emu_game_is_open() ? base_midi_out : -1;
}

void emu_game_set_midi_out(int out, const char* port)
{
    if (!emu_game_is_open())
        return;

    game_midi_out = out;
    game_midi_port = port;
    emu_game_apply_machine();
}

const char* emu_game_get_midi_port(void)
{
    return emu_game_is_open() ? game_midi_port.c_str() : "";
}

const char* emu_game_get_base_midi_port(void)
{
    return emu_game_is_open() ? base_midi_port.c_str() : "";
}

int emu_game_get_mt32_model(void)
{
    return emu_game_is_open() ? game_mt32_model : -1;
}

int emu_game_get_base_mt32_model(void)
{
    return emu_game_is_open() ? base_mt32_model : -1;
}

void emu_game_set_mt32_model(int model)
{
    if (!emu_game_is_open())
        return;

    game_mt32_model = model;
    emu_game_apply_machine();
}

int emu_game_get_volume(int level)
{
    return emu_game_is_open() ? game_volumes[level] : -1;
}

int emu_game_get_base_volume(int level)
{
    return emu_game_is_open() ? base_volumes[level] : -1;
}

int emu_game_get_mute(int level)
{
    return emu_game_is_open() ? game_mutes[level] : -1;
}

int emu_game_get_base_mute(int level)
{
    return emu_game_is_open() ? base_mutes[level] : -1;
}

void emu_game_set_level(int level, int volume, int mute, bool save)
{
    if (!emu_game_is_open())
        return;

    game_volumes[level] = volume;
    game_mutes[level] = mute;

    if (save)
        emu_game_apply_machine();
}

bool emu_game_has_overrides(void)
{
    return emu_game_is_open() && (!disk.GetOverrides().IsEmpty() || disk.HasStartupEdits());
}

bool emu_game_reset_settings(void)
{
    if (!emu_game_is_open())
        return false;

    gamepad_release_keys();
    bool cleared = disk.ClearOverrides();

    if (!cleared && !disk.GetOverrides().IsEmpty())
        return false;

    update_machines();
    apply_game_settings();
    emu_update_joystick_type();
    emu_update_cga_output();
    emu_audio_update_levels();
    emu_synth_update_game();
    return cleared;
}

static GameDescriptor export_descriptor(void)
{
    GameDescriptor out = disk.GetDescriptor();

    if (ignore_database_gamepads())
    {
        for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
            out.RemoveSection(GameDescriptor::GetGamepadSection(pad));

        out.Merge(disk.GetOverrides());
    }
    else
    {
        for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
        {
            std::string labels = std::string(GameDescriptor::GetGamepadSection(pad)) + "_labels";
            const GDOX_Gamepad_Game& changes = disk.GetOverrides().GetInfo().gamepads[pad];

            for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
            {
                if ((changes.targets[i] <= GDOX_GAMEPAD_TARGET_NONE) || out.Has(labels.c_str(), k_gamepad_inputs[i].id))
                    continue;

                std::string action = disk.GetBase().GetGamepadLabel(pad, i, changes.targets[i]);

                if (!action.empty())
                    out.Set(labels.c_str(), k_gamepad_inputs[i].id, action.c_str());
            }
        }
    }

    return out;
}

bool emu_game_save_descriptor(const char* path, const char* program)
{
    if (!emu_game_is_open())
        return false;

    GameDescriptor out = export_descriptor();

    if (IsValidPointer(program) && (program[0] != 0))
        out.Set("run", "exe", program);

    std::string folder = absolute_path(path_directory(path));
    std::string source = relative_path(absolute_path(disk.GetSourcePath()), folder);

    if (source == ".")
        out.Unset("game", "source");
    else
    {
        source += disk.GetSourceSetting().substr(strlen(disk.GetSourcePath()));
        out.Set("game", "source", source.c_str());
    }

    save_descriptor_paths(out, folder, false);

    static const char* const k_lists[3] = { "floppy_a", "floppy_b", "cdrom" };

    for (int i = 0; i < 3; i++)
    {
        const std::vector<std::string>& paths = i < 2 ? disk.GetFloppies(i) : disk.GetCdRoms();
        std::string value;

        for (size_t p = 0; p < paths.size(); p++)
        {
            std::string media = paths[p] == disk.GetRootPath() ? "." : descriptor_media_path(paths[p], folder);
            value += (p > 0 ? ", " : "") + media;
        }

        if (!value.empty())
            out.Set("drives", k_lists[i], value.c_str());
    }

    for (int i = 1; i < GDOX_MAX_HARD_DISKS; i++)
    {
        if (disk.GetHardDisk(i)[0] != 0)
            out.Set("drives", GameDescriptor::GetHardDiskKey(i),
                relative_path(absolute_path(disk.GetHardDisk(i)), folder).c_str());
    }

    out.SetKeys(emu_get_core()->GetKeyMap()->GetMerged());
    return out.WriteFile(path);
}

bool emu_game_save_image_descriptor(const char* image, std::string* path, std::string* error)
{
    static const char* const k_unset[][2] = { { "game", "folder" }, { "game", "free_mb" }, { "run", "voodoo_exe" },
        { "run", "voodoo_args" }, { "run", "program" }, { "run", "cwd" }, { "run", "setup_args" }, { "run", "on_exit" } };
    static const char* const k_sections[4] = { "dos", "env", "config_sys", "autoexec" };
    static const char* const k_lists[3] = { "floppy_a", "floppy_b", "cdrom" };
    static const char* const k_mpus[GDOX_MPU_MODE_COUNT] = { "off", "on", "uart" };
    *path = path_strip_extension(image) + ".gdox";

    if (!emu_game_is_open())
        return false;

    if (MediaFile::Exists(path->c_str()))
    {
        *error = path_filename(*path) + " is already there";
        return false;
    }

    GameDescriptor out = export_descriptor();
    std::string folder = path_directory(image);
    save_descriptor_paths(out, folder, true);

    if (disk.UsesVoodooExe())
    {
        out.Set("run", "exe", disk.GetDescriptor().GetInfo().voodoo_exe.c_str());
        out.Unset("run", "args");

        if (!disk.GetDescriptor().GetInfo().voodoo_args.empty())
            out.Set("run", "args", disk.GetDescriptor().GetInfo().voodoo_args.c_str());
    }

    for (size_t i = 0; i < sizeof(k_unset) / sizeof(k_unset[0]); i++)
        out.Unset(k_unset[i][0], k_unset[i][1]);

    for (int i = 0; i < 4; i++)
        out.RemoveSection(k_sections[i]);

    for (int i = 0; i < 3; i++)
    {
        const std::vector<std::string>& paths = i < 2 ? disk.GetFloppies(i) : disk.GetCdRoms();
        std::string value;

        for (size_t p = 0; p < paths.size(); p++)
        {
            if (relative_path(paths[p], config_temp_path) != paths[p])
            {
                *error = "The game's discs and floppies are in its ZIP";
                return false;
            }

            value += (p > 0 ? ", " : "") + relative_path(paths[p], folder);
        }

        if (!value.empty())
            out.Set("drives", k_lists[i], value.c_str());
    }

    for (int i = 1; i < GDOX_MAX_HARD_DISKS; i++)
    {
        if (disk.GetHardDisk(i)[0] != 0)
            out.Set("drives", GameDescriptor::GetHardDiskKey(i), relative_path(disk.GetHardDisk(i), folder).c_str());
    }

    const GDOX_Machine_Config& machine = disk.GetMachine();
    out.Set("game", "name", disk.GetName());
    out.Set("game", "source", path_filename(image).c_str());
    out.Set("machine", "ram_mb", std::to_string(machine.ram_size / (1024 * 1024)).c_str());
    out.Set("machine", "voodoo", k_voodoos[machine.voodoo]);
    out.Set("machine", "prefetch", machine.prefetch ? "on" : "off");
    out.Set("sound", "card", k_sound_cards[machine.sound_card].id);
    out.Set("sound", "irq", std::to_string(machine.sound_irq).c_str());
    out.Set("sound", "dma", std::to_string(machine.sound_dma).c_str());
    out.Set("sound", "mpu", k_mpus[machine.mpu]);
    out.Set("sound", "gus", machine.gus ? "on" : "off");
    out.Set("sound", "dss", emu_get_core()->GetMachineConfig().dss ? "on" : "off");

    if (machine.network_card == GDOX_NETWORK_CARD_NE2000)
    {
        char port[8];
        snprintf(port, sizeof(port), "%X", machine.network_base);
        out.Set("network", "card", "ne2000");
        out.Set("network", "port", port);
        out.Set("network", "irq", std::to_string(machine.network_irq).c_str());
    }

    out.Set("input", "mouse", k_mice[machine.mouse].id);
    out.SetKeys(emu_get_core()->GetKeyMap()->GetMerged());

    if (out.WriteFile(path->c_str()))
        return true;

    *error = "Unable to write " + path_filename(*path);
    return false;
}

bool emu_game_is_image(void)
{
    return emu_game_is_open() && disk.IsImage();
}

std::string emu_game_get_descriptor_location(void)
{
    if (!emu_game_is_open())
        return std::string();

    std::string folder = disk.IsImage() ? path_directory(disk.GetSourcePath()) :
        disk.IsWritingToSaves() ? std::string(disk.GetFolder()) : std::string(disk.GetSourcePath());
    return path_join(folder, safe_file_name(disk.GetName(), "Game") + ".gdox");
}

bool emu_game_has_program(void)
{
    return emu_game_is_open() && (disk.IsImage() || !disk.GetDescriptor().GetInfo().exe.empty());
}

std::string emu_game_get_key_map_path(void)
{
    if (!emu_game_is_open())
        return "";

    return disk.GetKeysPath();
}

const char* emu_game_get_keys(void)
{
    return emu_game_is_open() ? disk.GetDescriptor().GetInfo().keys.c_str() : "";
}

const FolderDisk_Result& emu_game_get_last_write_back(void)
{
    const Save_Report* report = find_report();
    return IsValidPointer(report) ? report->result : k_no_result;
}

const char* emu_game_get_last_write_back_name(void)
{
    const Save_Report* report = find_report();
    return IsValidPointer(report) ? report->name.c_str() : "";
}

const char* emu_game_get_last_write_back_folder(void)
{
    const Save_Report* report = find_report();
    return IsValidPointer(report) ? report->folder.c_str() : "";
}

bool emu_game_has_waiting_saves(void)
{
    const Save_Report* report = find_report();

    if (!IsValidPointer(report) || emu_game_is_open())
        return false;

    for (size_t i = 0; i < report->waiting.size(); i++)
    {
        if (FolderDisk::HasSession(report->waiting[i]))
            return true;
    }

    return false;
}

bool emu_game_discard_waiting_saves(void)
{
    std::map<std::string, Save_Report>::iterator it = save_reports.find(last_report);
    bool ok = true;

    if (emu_game_is_open() || (it == save_reports.end()))
        return false;

    for (size_t i = 0; i < it->second.waiting.size(); i++)
        ok = FolderDisk::DiscardSession(it->second.waiting[i]) && ok;

    if (!ok)
        return false;

    it->second.waiting.clear();
    it->second.result.kept = false;
    it->second.result.notes.push_back("The waiting saves were discarded");
    return true;
}

const char* emu_game_get_saves_path(void)
{
    saves_path = disk.IsOpen() ? disk.GetFolder() : "";
    return saves_path.c_str();
}

bool emu_game_has_setup(void)
{
    return emu_game_is_open() && !disk.GetDescriptor().GetInfo().setup_exe.empty();
}

int emu_game_get_program(void)
{
    return disk.IsOpen() ? disk.GetProgram() : (int)GDOX_GAME_PROGRAM_GAME;
}

void emu_game_apply_exit(void)
{
    disk.SetExit(config_game.on_exit - 1);
}

bool emu_game_set_program(int program)
{
    if (!emu_game_is_open())
        return false;

    GameDescriptor before = disk.GetOverrides();
    GameDescriptor overrides = before;

    if (overrides.IsEmpty())
        overrides.Parse("", k_empty_overrides, sizeof(k_empty_overrides) - 1);

    if (program == disk.GetBase().GetInfo().program)
        overrides.Unset("run", "program");
    else
        overrides.Set("run", "program", program == GDOX_GAME_PROGRAM_VOODOO ? "voodoo" : "game");

    if (same_overrides(before, overrides))
        return true;

    if (!disk.SaveOverrides(overrides))
    {
        gui_notify(gui_NotificationError, NULL, "Unable to save the game's settings", disk.GetError());
        return false;
    }

    notify_saved();
    return true;
}

bool emu_game_needs_restart(void)
{
    return emu_game_is_open() && (emu_game_is_detached() ||
        disk.NeedsRestart(emu_get_core()->GetPendingMachineConfig()));
}

bool emu_game_is_detached(void)
{
    return emu_game_is_open() && !preparing && !emu_hard_disk_is_game(0);
}

bool emu_game_close_detached(void)
{
    if (!emu_game_is_detached())
        return false;

    GeardoxCore* core = emu_get_core();
    std::string name = disk.GetName();
    GDOX_Boot_Device device = core->GetBootDevice();

    if (!emu_game_close())
    {
        gui_notify(gui_NotificationError, NULL, ("Unable to close " + name).c_str(), error_text.c_str());
        return false;
    }

    core->SetBootDevice(device);

    gui_notify(gui_NotificationInfo, ICON_MD_EJECT, (name + " closed").c_str(), "Its hard disk was detached");
    return true;
}

GameDisk* emu_game_get_disk(void)
{
    return &disk;
}

void emu_game_list_programs(const char* folder, std::vector<std::string>* programs)
{
    programs->clear();
    std::vector<std::string> folders;
    std::vector<std::string> files;

    if (!MediaFile::ListDirectory(folder, folders, files))
        return;

    for (size_t i = 0; i < files.size(); i++)
    {
        const char* name = files[i].c_str();

        if (ends_with_no_case(name, ".exe") || ends_with_no_case(name, ".com") || ends_with_no_case(name, ".bat"))
            programs->push_back(files[i]);
    }

    for (size_t f = 0; f < folders.size(); f++)
    {
        if (folders[f][0] == '.')
            continue;

        std::string sub(folder);
        append_path_component(sub, folders[f].c_str());
        std::vector<std::string> sub_folders;
        std::vector<std::string> sub_files;

        if (!MediaFile::ListDirectory(sub.c_str(), sub_folders, sub_files))
            continue;

        for (size_t i = 0; i < sub_files.size(); i++)
        {
            const char* name = sub_files[i].c_str();

            if (ends_with_no_case(name, ".exe") || ends_with_no_case(name, ".com") || ends_with_no_case(name, ".bat"))
                programs->push_back(folders[f] + "\\" + sub_files[i]);
        }
    }

    std::sort(programs->begin(), programs->end());
}

static void notify_descriptor_warnings(const GameDescriptor& descriptor, const char* path, const char* title)
{
    int count = descriptor.GetWarningCount();
    std::string detail;

    for (int i = 0; i < count; i++)
    {
        Log("%s: %s", path, descriptor.GetWarning(i));

        if (i < k_max_descriptor_warnings)
            detail += std::string(i > 0 ? "\n" : "") + descriptor.GetWarning(i);
    }

    if (count > k_max_descriptor_warnings)
        detail += format_string("\nand %d more", count - k_max_descriptor_warnings);

    if (count > 0)
        gui_notify(gui_NotificationWarning, ICON_MD_VIDEOGAME_ASSET, title, detail.c_str(), NULL,
            gui_NotificationDurationLong);
}

static void notify_message(const GameDisk_Message& message, std::string& recognition)
{
    switch (message.kind)
    {
        case GAME_DISK_MESSAGE_RECOVERED:
            gui_notify(gui_NotificationWarning, ICON_MD_RESTORE, message.title.c_str(), message.detail.c_str());
            break;
        case GAME_DISK_MESSAGE_READ_ONLY:
        case GAME_DISK_MESSAGE_MACHINE:
            gui_notify(gui_NotificationInfo, ICON_MD_FOLDER, message.title.c_str(), message.detail.c_str(), NULL,
                gui_NotificationDurationLong);
            break;
        case GAME_DISK_MESSAGE_RECOGNISED:
            recognition = message.title;
            if (message.detail.compare(0, strlen(disk.GetName()), disk.GetName()) == 0)
                recognition += message.detail.substr(strlen(disk.GetName()));
            break;
        case GAME_DISK_MESSAGE_REFUSED:
            gui_notify(gui_NotificationError, ICON_MD_SAVE, message.title.c_str(), message.detail.c_str());
            break;
        case GAME_DISK_MESSAGE_VOODOO:
            gui_notify(gui_NotificationWarning, ICON_MD_VIDEOGAME_ASSET, message.title.c_str(), message.detail.c_str(), NULL,
                gui_NotificationDurationLong);
            break;
        case GAME_DISK_MESSAGE_UNRECOGNISED:
        {
            std::string detail = message.detail + ",\nor choose it in Game > Game Files > Save Descriptor";
            gui_notify(gui_NotificationInfo, ICON_MD_VIDEOGAME_ASSET, message.title.c_str(), detail.c_str(), NULL,
                gui_NotificationDurationLong);
            break;
        }
        case GAME_DISK_MESSAGE_VOODOO_DRIVER:
        {
            std::string detail = message.detail.empty() ? std::string() : message.detail + "\n";
            detail += "Import it in Video > 3dfx Voodoo Driver";
            gui_notify(gui_NotificationWarning, ICON_MD_VIDEOGAME_ASSET, message.title.c_str(), detail.c_str(), NULL,
                gui_NotificationDurationLong);
            break;
        }
        default:
            gui_notify(gui_NotificationWarning, ICON_MD_STORAGE, message.title.c_str(), message.detail.c_str());
            break;
    }
}

static const std::vector<std::pair<std::string, std::string> >& get_game_keys(void)
{
    if (!game_keys.empty())
        return game_keys;

    for (size_t i = 0; i < sizeof(k_game_keys) / sizeof(k_game_keys[0]); i++)
        game_keys.push_back(std::make_pair(std::string(k_game_keys[i][0]), std::string(k_game_keys[i][1])));

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
    {
        game_keys.push_back(std::make_pair(std::string("sound"), std::string(k_audio_levels[i].volume_key)));

        if (IsValidPointer(k_audio_levels[i].mute_key))
            game_keys.push_back(std::make_pair(std::string("sound"), std::string(k_audio_levels[i].mute_key)));
    }

    return game_keys;
}

static bool same_overrides(const GameDescriptor& a, const GameDescriptor& b)
{
    return (a.IsEmpty() && b.IsEmpty()) || (a.Write() == b.Write());
}

static void notify_saved(void)
{
    std::string name = disk.GetName();

    if (disk.GetOverrides().IsEmpty())
        gui_notify(gui_NotificationInfo, ICON_MD_VIDEOGAME_ASSET, (name + " uses its defaults again").c_str(), NULL,
            "game_settings");
    else
        gui_notify(gui_NotificationInfo, ICON_MD_VIDEOGAME_ASSET, ("Saved for " + name + " only").c_str(),
            "Forget them in Game > Game Files", "game_settings");
}

static void notify_shadowed(void)
{
    const GameDescriptor& overrides = disk.GetOverrides();
    const GameDescriptor& base = disk.GetBase();
    u64 size = 0;
    s64 descriptor_time = 0;
    s64 overrides_time = 0;
    bool editable = current_found.inner.empty() || GameDescriptor::IsDescriptor(current_found.inner.c_str());

    if (overrides.IsEmpty() || disk.IsFromDatabase() || !editable ||
        !MediaFile::GetFileInfo(disk.GetDescriptorPath(), &size, &descriptor_time) ||
        !MediaFile::GetFileInfo(disk.GetSettingsPath(), &size, &overrides_time) || (descriptor_time <= overrides_time))
        return;

    std::vector<std::pair<std::string, std::string> > keys = get_game_keys();

    for (int p = 0; p < GDOX_MAX_GAMEPADS; p++)
    {
        std::string section = GameDescriptor::GetGamepadSection(p);
        keys.push_back(std::make_pair(section, std::string("use")));
        keys.push_back(std::make_pair(section, std::string("mouse")));

        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
            keys.push_back(std::make_pair(section, std::string(k_gamepad_inputs[i].id)));
    }

    keys.push_back(std::make_pair(std::string("dos"), std::string("system")));
    keys.push_back(std::make_pair(std::string("run"), std::string("program")));
    std::string names;

    for (size_t i = 0; i < keys.size(); i++)
    {
        const char* section = keys[i].first.c_str();
        const char* key = keys[i].second.c_str();

        if (overrides.Has(section, key) && base.Has(section, key) && (overrides.Get(section, key) != base.Get(section, key)))
            names += (names.empty() ? "" : ", ") + keys[i].first + "." + keys[i].second;
    }

    if (names.empty())
        return;

    names += "\nForget them in Game > Game Files";
    gui_notify(gui_NotificationWarning, ICON_MD_VIDEOGAME_ASSET, "Your changes override the edited game descriptor",
        names.c_str());
    disk.SaveOverrides(GameDescriptor(overrides));
}

int emu_game_get_system(void)
{
    return disk.IsOpen() ? disk.GetSystem() : -1;
}

int emu_game_get_base_system(void)
{
    if (!disk.IsOpen())
        return -1;

    int system = disk.GetBase().GetInfo().system;
    return system >= 0 ? system : disk.HasMSDOS() ? (int)GDOX_GAME_SYSTEM_MSDOS : (int)GDOX_GAME_SYSTEM_FREEDOS;
}

// The open game's own DOS, kept with its overrides. The disk is built again when the game opens next
bool emu_game_set_system(int system)
{
    if (!emu_game_is_open())
        return false;

    GameDescriptor before = disk.GetOverrides();
    GameDescriptor overrides = before;

    if (overrides.IsEmpty())
        overrides.Parse("", k_empty_overrides, sizeof(k_empty_overrides) - 1);

    if (system < 0)
        overrides.Unset("dos", "system");
    else
        overrides.Set("dos", "system", system == GDOX_GAME_SYSTEM_MSDOS ? "msdos" : "freedos");

    if (same_overrides(before, overrides))
        return true;

    if (!disk.SaveOverrides(overrides))
    {
        gui_notify(gui_NotificationError, NULL, "Unable to save the game's settings", disk.GetError());
        return false;
    }

    notify_saved();
    return true;
}

bool emu_game_get_found(GameDisk_Found* found)
{
    if (!disk.IsOpen())
        return false;

    *found = current_found;
    return true;
}

void emu_game_config_to_settings(const config_Machine& machine, GDOX_Machine_Settings* settings)
{
    settings->model = machine.model;
    settings->cpu_mhz = machine.cpu_mhz;
    settings->ram_mb = machine.ram_mb;
    settings->fpu = machine.fpu;
    settings->floppy_type[0] = machine.floppy_type[0];
    settings->floppy_type[1] = machine.floppy_type[1];
    settings->sound_card = machine.sound_card;
    settings->sound_irq = machine.sound_irq;
    settings->sound_dma = machine.sound_dma;
    settings->mpu = machine.mpu;
    settings->gus = machine.gus ? 1 : 0;
    settings->dss = machine.dss ? 1 : 0;
    settings->video_card = machine.video_card;
    settings->voodoo = machine.voodoo;
    settings->prefetch = machine.prefetch ? 1 : 0;
    settings->mouse = machine.mouse;
    settings->cdrom = machine.cdrom;
    settings->cdrom_speed = machine.cdrom_speed;
    settings->drive_timing = machine.drive_timing;
    settings->speed_mode = machine.turbo ? 1 : 0;
    settings->network_card = machine.network_card;
    settings->network_base = machine.network_base;
    settings->network_irq = machine.network_irq;
    settings->com_link[0] = machine.com_link[0];
    settings->com_link[1] = machine.com_link[1];
}

static void overlay_settings(config_Machine* machine, const GDOX_Machine_Settings& game)
{
    machine->model = game.model >= 0 ? game.model : machine->model;
    machine->cpu_mhz = game.cpu_mhz > 0 ? game.cpu_mhz : machine->cpu_mhz;
    machine->ram_mb = game.ram_mb > 0 ? game.ram_mb : machine->ram_mb;
    machine->fpu = game.fpu >= 0 ? game.fpu : machine->fpu;

    for (int i = 0; i < 2; i++)
        machine->floppy_type[i] = game.floppy_type[i] > 0 ? game.floppy_type[i] : machine->floppy_type[i];

    machine->sound_card = game.sound_card >= 0 ? game.sound_card : machine->sound_card;
    machine->sound_irq = game.sound_irq > 0 ? game.sound_irq : machine->sound_irq;
    machine->sound_dma = game.sound_dma > 0 ? game.sound_dma : machine->sound_dma;
    machine->mpu = game.mpu >= 0 ? game.mpu : machine->mpu;
    machine->gus = game.gus >= 0 ? game.gus != 0 : machine->gus;
    machine->dss = game.dss >= 0 ? game.dss != 0 : machine->dss;
    machine->video_card = game.video_card >= 0 ? game.video_card : machine->video_card;
    machine->voodoo = game.voodoo >= 0 ? game.voodoo : machine->voodoo;
    machine->prefetch = game.prefetch >= 0 ? game.prefetch != 0 : machine->prefetch;
    machine->mouse = game.mouse >= 0 ? game.mouse : machine->mouse;
    machine->cdrom = game.cdrom >= 0 ? game.cdrom : machine->cdrom;
    machine->cdrom_speed = game.cdrom_speed >= 0 ? game.cdrom_speed : machine->cdrom_speed;
    machine->drive_timing = game.drive_timing >= 0 ? game.drive_timing : machine->drive_timing;
    machine->turbo = game.speed_mode >= 0 ? game.speed_mode != 0 : machine->turbo;
    machine->network_card = game.network_card >= 0 ? game.network_card : machine->network_card;
    machine->network_base = game.network_base > 0 ? game.network_base : machine->network_base;
    machine->network_irq = game.network_irq > 0 ? game.network_irq : machine->network_irq;

    for (int i = 0; i < 2; i++)
        machine->com_link[i] = game.com_link[i] >= 0 ? game.com_link[i] : machine->com_link[i];
}

// The menus show the game's machine: the descriptor and its overrides over the user's. The base leaves out the
// overrides, so a change can be told from it
static void update_machines(void)
{
    GDOX_Machine_Settings user;
    GDOX_Machine_Settings game;
    GDOX_Machine_Settings without;
    const GameDescriptor& overrides = disk.GetOverrides();
    const GameDescriptor& base = disk.GetBase();
    const std::vector<std::pair<std::string, std::string> >& keys = get_game_keys();
    GameDescriptor stripped = disk.GetDescriptor();

    emu_game_config_to_settings(config_machine, &user);
    disk.GetGameSettings(user, &game);
    game_machine = config_machine;
    overlay_settings(&game_machine, game);

    for (size_t i = 0; i < keys.size(); i++)
    {
        const char* section = keys[i].first.c_str();
        const char* key = keys[i].second.c_str();

        if (!overrides.Has(section, key))
            continue;

        if (base.Has(section, key))
            stripped.Set(section, key, base.Get(section, key).c_str());
        else
            stripped.Unset(section, key);
    }

    GameDisk::GetGameSettings(stripped, user, &without, disk.GetSystem());
    base_machine = config_machine;
    overlay_settings(&base_machine, without);

    if ((base_machine.voodoo == GDOX_VOODOO_NONE) && disk.IsVoodooChosen())
        base_machine.voodoo = GDOX_VOODOO_1;

    game_joystick = disk.GetDescriptor().GetInfo().joystick;
    base_joystick = stripped.GetInfo().joystick;
    game_cga_output = disk.GetDescriptor().GetInfo().cga_output;
    base_cga_output = stripped.GetInfo().cga_output;
    game_midi = disk.GetDescriptor().GetInfo().midi;
    base_midi = stripped.GetInfo().midi;
    game_midi_out = disk.GetDescriptor().GetInfo().midi_out;
    base_midi_out = stripped.GetInfo().midi_out;
    game_midi_port = disk.GetDescriptor().GetInfo().midi_port;
    base_midi_port = stripped.GetInfo().midi_port;
    game_mt32_model = disk.GetDescriptor().GetInfo().mt32_model;
    base_mt32_model = stripped.GetInfo().mt32_model;

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
    {
        game_volumes[i] = disk.GetDescriptor().GetInfo().volumes[i];
        base_volumes[i] = stripped.GetInfo().volumes[i];
        game_mutes[i] = disk.GetDescriptor().GetInfo().mutes[i];
        base_mutes[i] = stripped.GetInfo().mutes[i];
    }
}

static void apply_game_settings(void)
{
    GDOX_Machine_Settings user;
    GDOX_Machine_Settings game;
    emu_game_config_to_settings(config_machine, &user);
    disk.GetGameSettings(user, &game);
    emu_merge_state_machine(&game);
    emu_get_core()->SetGameSettings(game, disk.GetName());
}

void emu_game_refresh_settings(void)
{
    if (emu_game_is_open())
        apply_game_settings();
}

static std::string absolute_path(const std::string& path)
{
#if defined(_WIN32)
    wchar_t full[GDOX_MAX_PATH];
    DWORD length = GetFullPathNameW(utf8_to_wstring(path.c_str()).c_str(), GDOX_MAX_PATH, full, NULL);
    if (length && (length < GDOX_MAX_PATH))
        return path_forward_slashes(wstring_to_utf8(full));
#else
    bool folder = MediaFile::IsDirectory(path.c_str());
    char* full = realpath(folder ? path.c_str() : path_directory(path).c_str(), NULL);
    if (full)
    {
        std::string result(full);
        free(full);
        return folder ? result : path_join(result, path_filename(path));
    }
#endif

    if (is_absolute_path(path))
        return path;

    char* directory = SDL_GetCurrentDirectory();
    if (!directory)
        return path;

    std::string result = path_join(directory, path);
    SDL_free(directory);
    return result;
}

static std::string relative_path(const std::string& path, const std::string& folder)
{
    std::string prefix = path_forward_slashes(trim_trailing_separators(folder)) + "/";
    std::string normal = path_forward_slashes(path);

    if (!folder.empty() && (path_forward_slashes(trim_trailing_separators(path)) + "/" == prefix))
        return ".";

    if (folder.empty() || (normal.compare(0, prefix.size(), prefix) != 0))
        return path;

    return normal.substr(prefix.size());
}

static std::string descriptor_media_path(const std::string& path, const std::string& folder)
{
    if (ends_with_no_case(disk.GetSourcePath(), ".zip"))
    {
        std::string inside = relative_path(path, disk.GetRootPath());

        if (inside != path)
            return inside;
    }

    std::string full = absolute_path(path);
    std::string relative = relative_path(full, folder);
    return relative == "." ? full : relative;
}

static void save_descriptor_paths(GameDescriptor& out, const std::string& folder, bool image)
{
    static const char* const k_directories[] = { "save_states_dir", "screenshots_dir", "video_recording_dir" };
    static const char* const k_resources[][2] = {
        { "sound", "mt32_rom_dir" }, { "sound", "gm_soundfont_file" },
        { "sound", "gus_software_file" }, { "machine", "glide_driver_file" } };

    for (size_t i = 0; i < sizeof(k_directories) / sizeof(k_directories[0]); i++)
    {
        std::string path = disk.GetOutputDirectory(k_directories[i]);

        if (!path.empty())
            out.Set("game", k_directories[i], relative_path(absolute_path(path), folder).c_str());
    }

    for (size_t i = 0; i < sizeof(k_resources) / sizeof(k_resources[0]); i++)
    {
        const char* section = k_resources[i][0];
        const char* key = k_resources[i][1];
        std::string path = disk.GetMediaPath(out.Get(section, key));

        if (path.empty())
            continue;

        if (image && (relative_path(path, config_temp_path) != path))
            out.Unset(section, key);
        else if (image)
            out.Set(section, key, relative_path(path, folder).c_str());
        else
            out.Set(section, key, descriptor_media_path(path, folder).c_str());
    }
}

static std::string write_list(const std::vector<std::string>& paths, const char* name)
{
    std::string text;

    for (size_t i = 0; i < paths.size(); i++)
        text += paths[i] + "\n";

    std::string list = path_join(config_temp_path, path_filename(disk.GetFolder()) + "." + name);
    MediaFile* file = MediaFile::OpenNewFile(list.c_str());

    if (IsValidPointer(file))
    {
        file->WriteAt(0, text.data(), text.size());
        file->Flush();
        SafeDelete(file);
    }

    return list;
}

static void merge_write_backs(FolderDisk_Result* merged, std::vector<std::string>* waiting)
{
    std::vector<FolderDisk_Result> results;
    emu_hard_disk_take_write_backs(&results);
    *merged = FolderDisk_Result();
    merged->done = !results.empty();
    merged->kept = true;
    waiting->clear();

    for (size_t i = 0; i < results.size(); i++)
    {
        const FolderDisk_Result& r = results[i];
        std::string name = r.path == disk.GetSourcePath() ? std::string() : path_filename(r.path) + ": ";
        merged->done = merged->done && r.done;
        merged->refused = merged->refused || r.refused;
        merged->kept = merged->kept && (r.done || r.kept);
        merged->written += r.written;
        merged->deleted += r.deleted;
        merged->directories += r.directories;
        merged->failed += r.failed;
        merged->files.insert(merged->files.end(), r.files.begin(), r.files.end());

        if (!r.done && r.kept)
            waiting->push_back(r.data);

        for (size_t n = 0; n < r.notes.size(); n++)
            merged->notes.push_back(name + r.notes[n]);
    }

    merged->kept = merged->kept && !merged->done;

    if (!results.empty())
        keep_report(*merged, *waiting);
}

static void notify_write_back(const FolderDisk_Result& result)
{
    std::string title;
    std::string detail;
    FolderDisk::Describe(result, disk.GetName(), &title, &detail);

    if (title.empty())
        return;

    if (result.done)
        gui_notify(gui_NotificationInfo, ICON_MD_SAVE, title.c_str());
    else
        gui_notify(gui_NotificationError, ICON_MD_SAVE, title.c_str(), detail.c_str(), NULL, gui_NotificationDurationLong);
}

static void keep_report(const FolderDisk_Result& result, const std::vector<std::string>& waiting)
{
    std::string key = std::string(disk.GetSourcePath()) + "|" + disk.GetName();
    Save_Report& report = save_reports[key];
    report.name = disk.GetName();
    report.folder = disk.GetSavesPath();
    report.result = result;
    report.waiting = waiting;
    last_report = key;
}

static const Save_Report* find_report(void)
{
    std::string key = emu_game_is_open() ? std::string(disk.GetSourcePath()) + "|" + disk.GetName() : last_report;
    std::map<std::string, Save_Report>::const_iterator it = save_reports.find(key);
    return it == save_reports.end() ? NULL : &it->second;
}

static bool is_cdrom_replaced(void)
{
    Media* media = emu_get_core()->GetMedia();

    if (!media->IsReady())
        return false;

    const std::vector<std::string>& cds = disk.GetCdRoms();
    std::string path = trim_trailing_separators(media->GetFilePath());

    for (size_t i = 0; i < cds.size(); i++)
    {
        if (trim_trailing_separators(cds[i]) == path)
            return false;
    }

    return true;
}
