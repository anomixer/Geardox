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

#define GUI_MENUS_IMPORT
#include "gui_menus.h"
#include "gui_gamepad.h"
#include "gui.h"
#include "gui_filedialogs.h"
#include "gui_popups.h"
#include "gui_actions.h"
#include "gui_colors.h"
#include "gui_floppy.h"
#include "gui_hard_disks.h"
#include "gui_notifications.h"
#include "gui_shader.h"
#include "config.h"
#include "application.h"
#include "display.h"
#include "gamepad.h"
#include "sound_queue.h"
#include "emu.h"
#include "emu_game.h"
#include "emu_dev.h"
#include "emu_midi.h"
#include "emu_synth.h"
#include "emu_dos.h"
#include "midi_port.h"
#include "gui_game.h"
#include "gui_network.h"
#include "emu_net.h"
#include "gui_dos.h"
#include "ogl_renderer.h"
#include "ogl_shader_chain.h"
#include "shader_preset.h"
#include "utils.h"
#include "geardox.h"
#include "drive/hard_disk_image.h"
#include "media/media_file.h"
#include "video/video.h"
#include "rewind.h"
#include "events.h"
#include "game_focus.h"
#include "debug/gui_debug_i386.h"
#include "hotkeys.h"
#include "input_macro.h"

static bool open_rom = false;
static bool open_state = false;
static bool save_state = false;
static bool open_about = false;
static bool open_load_defaults = false;
static bool save_screenshot = false;
static bool save_vgm = false;
static bool save_video = false;
static bool choose_savestates_path = false;
static bool choose_savefiles_path = false;
static bool choose_mt32_path = false;
static bool choose_soundfont = false;
static bool choose_screenshots_path = false;
static bool choose_video_recordings_path = false;
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
static bool open_physical_cdrom = false;
#endif
static const GuiColor& machine_warning_color = amber;
static const GuiColor& machine_game_color = orange;
static const GuiColor& machine_descriptor_color = violet;
static const GuiColor& machine_database_color = cornflower;
static config_Machine* menu_settings = &config_machine;
static std::vector<MidiPortInfo> midi_ports;
static bool midi_ports_pending = false;
static const GuiColor& service_mcp_http_color = green;
static const GuiColor& service_mcp_stdio_color = amber;
static const GuiColor& midi_playing_color = green;
static const GuiColor& midi_stopped_color = red;
static const GuiColor& ultrasnd_imported_color = green;
static const GuiColor& ultrasnd_missing_color = red;
static const char* const k_voodoo_cards[GDOX_VOODOO_COUNT] = { "No 3D Card", "3dfx Voodoo Graphics", "3dfx Voodoo2", "3dfx Voodoo2 SLI" };
static const GuiColor& rewind_recording_color = green;
static const GuiColor& rewind_stopped_color = red;
static const GuiColor& video_recording_color = red;
static const GuiColor& vgm_recording_color = red;

static void menu_geardox(void);
static void menu_rewind(void);
static void menu_drives(void);
static void menu_cdrom(void);
static void menu_emulator(void);
static void menu_machine(void);
static bool menu_machine_model(void);
static bool menu_machine_cpu_speed(const GDOX_Machine_Profile& profile);
static bool menu_machine_ram(const GDOX_Machine_Profile& profile);
static bool menu_machine_fpu(const GDOX_Machine_Profile& profile);
static bool menu_machine_prefetch(const GDOX_Machine_Profile& profile);
static bool menu_machine_sound(void);
static bool menu_machine_video(void);
static bool menu_machine_mouse(void);
static bool menu_machine_network(void);
static bool menu_machine_serial_ports(void);
static bool menu_machine_network_choice(const char* name, const char* id, const char* key, int count, const int* values,
    const char* const* labels, int* setting, int base, bool enabled);
static bool menu_machine_cdrom_drive(void);
static bool menu_machine_cdrom_speed(void);
static bool menu_machine_drive_timing(void);
static bool menu_machine_floppy(int drive);
static const char* get_machine_fpu_text(const GDOX_Machine_Profile& profile);
static void menu_machine_hardware(const GDOX_Machine_Config& config);
static void get_machine_hardware(const GDOX_Machine_Config& config, char* text, size_t text_size);
static void menu_boot_device(void);
static void draw_machine_profile_tooltip(GDOX_Machine_Model model);
static void get_machine_summary(const GDOX_Machine_Config& config, char* text, size_t text_size);
static float get_combo_items_width(const char* items);
static bool menu_machine_sound_resource(const char* name, const char* id, const char* key, const u8* values, int* setting,
    int base, bool enabled);
static bool menu_machine_sound_mpu(int card);
static bool menu_machine_sound_toggle(const char* name, const char* key, const char* tooltip, bool* setting);
static ImVec4 get_game_source_color(int source);
static bool begin_game_menu(const char* label, int source, bool enabled = true);
static bool begin_game_combo(const char* id, const char* preview, int source);
static void get_game_default_label(const char* value, char* label, size_t label_size);
static bool game_default_item(const char* label, int source);
static void draw_directory_tooltip(int option, const char* default_path, const char* custom, const char* about,
    bool media);
static bool draw_directory_menu(const char* id, const char* locations, int* option, const char* default_path,
    std::string* path, char* buffer, int buffer_size, bool* choose, const char* about, bool media);
static void menu_video(void);
static void menu_video_monitor_controls(void);
static void menu_input(void);
static void menu_audio(void);
static void menu_audio_level(int level);
static void menu_audio_level_default(int level, int volume_source, int mute_source);
static void menu_audio_level_mute(int level, int source);
static void menu_audio_level_volume(int level, int source);
static int get_volume_percent(float volume);
static void menu_audio_midi(void);
static void menu_audio_midi_out(const char* label, int synth, int* out, std::string* port);
static void menu_audio_midi_port(const char* id, std::string* port);
static void menu_audio_midi_game_music(void);
static void menu_audio_synths(void);
static void menu_audio_synth_mt32(void);
static void menu_audio_synth_mt32_model(void);
static void menu_audio_synth_gm(void);
static void draw_synth_location_tooltip(int engine, int option, const char* custom, const char* about);
static void menu_audio_ultrasnd(void);
static void menu_audio_awe32(void);
static void menu_video_glide(void);
static const char* get_builtin_label(int engine);
static int find_midi_port(const char* port);
static void update_midi_ports(void);
static void menu_debug(void);
static void menu_about(void);
static void draw_background_color_menu(const char* label, int theme);
static void draw_mcp_status(void);
static void draw_recording_status(const char* status, ImVec4 color, float dot_radius, float dot_width);
static void file_dialogs(void);
static bool media_menu_actions_enabled(void);
static void gamepad_configuration_item(const char* text, int* button, int player);
static void hotkey_configuration_item(const char* text, config_Hotkey* hotkey);
static void hotkey_configuration_menu(bool debug);
static void gamepad_device_selector(int player);
static void menu_input_gamepad(int pad);
static void gamepad_choice_selector(int pad, bool use);
static void draw_savestate_slot_info(int slot);

void gui_init_menus(void)
{
    gui_shortcut_open_rom = false;
}

void gui_main_menu(void)
{
    open_rom = false;
    open_state = false;
    save_state = false;
    open_about = false;
    open_load_defaults = false;
    save_screenshot = false;
    save_vgm = false;
    save_video = false;
    choose_savestates_path = false;
    choose_savefiles_path = false;
    choose_mt32_path = false;
    choose_soundfont = false;
    choose_screenshots_path = false;
    choose_video_recordings_path = false;
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    open_physical_cdrom = false;
#endif

    if (application_show_menu && ImGui::BeginMainMenuBar())
    {
        menu_geardox();
        gui_game_menu();
        gui_dos_menu();
        menu_drives();
        menu_emulator();
        menu_video();
        menu_input();
        menu_audio();
        gui_network_menu();
        menu_debug();
        menu_about();
        draw_mcp_status();

        gui_main_menu_height = (int)ImGui::GetWindowSize().y;

        ImGui::EndMainMenuBar();
    }

    file_dialogs();
}

bool gui_push_game_source_color(int source)
{
    if (source == Emu_Game_Source_User)
        return false;

    ImGui::PushStyleColor(ImGuiCol_Text, get_game_source_color(source));
    return true;
}

void gui_draw_game_source_tooltip(int source)
{
    if (source == Emu_Game_Source_Change)
        ImGui::TextColored(get_game_source_color(source), "Changed for this game only.");
    else if (source == Emu_Game_Source_Descriptor)
        ImGui::TextColored(get_game_source_color(source), "%s", emu_game_is_from_database() ?
            "Set by the game database." : "Set by the game descriptor.");
}

static void menu_geardox(void)
{
    if (ImGui::BeginMenu(GDOX_TITLE))
    {
        gui_in_use = true;
        bool media_actions_enabled = media_menu_actions_enabled();
        bool loading = gui_is_rom_loading() || emu_is_media_loading();
        bool powered_on = !emu_is_empty();

        if (ImGui::MenuItem("Power On", config_hotkeys[config_HotkeyIndex_PowerOn].str, false, !loading && !powered_on))
        {
            gui_action_power_on();
        }

        if (ImGui::MenuItem("Power Off", config_hotkeys[config_HotkeyIndex_PowerOff].str, false, !loading && powered_on))
        {
            gui_action_power_off();
        }

        if (ImGui::MenuItem("Reset", config_hotkeys[config_HotkeyIndex_Reset].str, false, media_actions_enabled))
        {
            gui_action_reset();
        }

        if (ImGui::BeginMenu("Reset and Boot From", media_actions_enabled))
        {
            menu_boot_device();
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem("Pause", config_hotkeys[config_HotkeyIndex_Pause].str, &config_emulator.paused, media_actions_enabled))
        {
            gui_action_pause();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Fast Forward"))
        {
            if (ImGui::MenuItem("Enabled", config_hotkeys[config_HotkeyIndex_FFWD].str, &config_emulator.ffwd, media_actions_enabled))
            {
                gui_action_ffwd();
            }

            if (ImGui::BeginMenu("Speed"))
            {
                const char* speeds = "X 1.5\0X 2\0X 2.5\0X 3\0Unlimited\0\0";
                ImGui::PushItemWidth(get_combo_items_width(speeds));
                ImGui::Combo("##fwd", &config_emulator.ffwd_speed, speeds);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Rewind"))
        {
            menu_rewind();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Run-Ahead"))
        {
            const char* frames = "Disabled\0" "1 Frame\0" "2 Frames\0" "3 Frames\0\0";
            ImGui::PushItemWidth(get_combo_items_width(frames));
            ImGui::Combo("##runahead", &config_emulator.runahead, frames);
            ImGui::PopItemWidth();

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Reduces input lag by speculatively running extra frames each update.");
                ImGui::Text("Every frame multiplies CPU cost, so use the lowest value that feels right.");
                ImGui::Text("Lowered while the computer can't keep full speed with it.");
                ImGui::Text("Ignored while fast-forwarding or using the debugger.");
                ImGui::EndTooltip();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Savestates"))
        {
            if (ImGui::MenuItem("Save As...", "", false, media_actions_enabled))
                save_state = true;

            if (ImGui::MenuItem("Load From...", "", false, media_actions_enabled))
                open_state = true;

            ImGui::Separator();

            if (ImGui::BeginMenu("Slot"))
            {
                const char* slots = "Slot 1\0Slot 2\0Slot 3\0Slot 4\0Slot 5\0\0";
                ImGui::PushItemWidth(get_combo_items_width(slots));
                ImGui::Combo("##slot", &config_emulator.save_slot, slots);
                ImGui::PopItemWidth();

                ImGui::Separator();
                draw_savestate_slot_info(config_emulator.save_slot);
                ImGui::EndMenu();
            }

            if (ImGui::MenuItem("Save", config_hotkeys[config_HotkeyIndex_SaveState].str, false, media_actions_enabled))
            {
                gui_action_save_state(NULL);
            }

            if (ImGui::MenuItem("Load", config_hotkeys[config_HotkeyIndex_LoadState].str, false, media_actions_enabled))
            {
                gui_action_load_state(NULL);
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Slot: %d", config_emulator.save_slot + 1);
                ImGui::Separator();
                draw_savestate_slot_info(config_emulator.save_slot);
                ImGui::EndTooltip();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Screenshots"))
        {
            if (ImGui::MenuItem("Save As...", "", false, media_actions_enabled))
            {
                save_screenshot = true;
            }

            if (ImGui::MenuItem("Save", config_hotkeys[config_HotkeyIndex_Screenshot].str, false, media_actions_enabled))
            {
                gui_action_save_screenshot(NULL);
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Video Recording"))
        {
            bool is_recording = emu_is_video_recording();

            if (ImGui::MenuItem("Start Recording As...", "", false, !is_recording && media_actions_enabled))
            {
                save_video = true;
            }

            if (ImGui::MenuItem("Start Recording", config_hotkeys[config_HotkeyIndex_VideoRecording].str, false,
                !is_recording && media_actions_enabled))
            {
                gui_action_start_video_recording(NULL);
            }

            if (ImGui::MenuItem("Stop Recording", config_hotkeys[config_HotkeyIndex_VideoRecording].str, false, is_recording))
            {
                gui_action_stop_video_recording();
            }

            ImGui::Separator();

            if (ImGui::BeginMenu("Scale", !is_recording))
            {
                ImGui::PushItemWidth(100.0f);
                ImGui::SliderInt("##video_recording_scale", &config_video.recording_scale, 1, 20, "%dx");
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Aspect Ratio", !is_recording))
            {
                const char* ratios = "Follow Screen\0Square Pixels (1:1 PAR)\0Standard (4:3 DAR)\0"
                    "Wide (16:9 DAR)\0Wide (16:10 DAR)\0\0";
                ImGui::PushItemWidth(get_combo_items_width(ratios));
                ImGui::Combo("##video_recording_ratio", &config_video.recording_ratio, ratios);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Quality", !is_recording))
            {
                const char* qualities = "Low\0Medium\0High\0Lossless (Uncompressed)\0Lossless (Compressed)\0\0";
                ImGui::PushItemWidth(get_combo_items_width(qualities));
                ImGui::Combo("##video_recording_quality", &config_video.recording_quality, qualities);
                ImGui::PopItemWidth();
                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Low and Medium halve the color resolution, best used at 2x or higher.");
                    ImGui::Text("Lossless (Uncompressed) produces very large files.");
                    ImGui::Text("Lossless (Compressed) stores PNG frames, it needs an FFmpeg based player like VLC or mpv.");
                    ImGui::EndTooltip();
                }
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Load Default Settings", NULL, false, !gui_is_rom_loading() && !emu_is_media_loading()))
        {
            open_load_defaults = true;
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Quit", config_hotkeys[config_HotkeyIndex_Quit].str))
        {
            application_trigger_quit();
        }

        ImGui::EndMenu();
    }
}

static void menu_rewind(void)
{
    if (ImGui::MenuItem("Enabled", NULL, &config_rewind.enabled))
    {
        rewind_reset();
    }

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        if (config_hotkeys[config_HotkeyIndex_Rewind].str[0] != 0)
            ImGui::Text("Hold %s to rewind.", config_hotkeys[config_HotkeyIndex_Rewind].str);
        ImGui::Text("Rewind uses save states while it runs, which costs performance.");
        ImGui::Text("If you don't use rewind, keep it disabled.");
        ImGui::EndTooltip();
    }

    int max_steps = REWIND_MEMORY_MAX_MB / REWIND_MEMORY_STEP_MB;
    int steps = CLAMP(config_rewind.memory_mb / REWIND_MEMORY_STEP_MB, 1, max_steps);
    char memory_format[32];
    snprintf(memory_format, sizeof(memory_format), "%d MB", steps * REWIND_MEMORY_STEP_MB);
    const char* rate_format = (config_rewind.frames_per_snapshot == 1) ? "Every frame" : "Every %d frames";
    ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput;

    ImGui::PushItemWidth(ImGui::CalcTextSize("Every 60 frames").x + (ImGui::GetStyle().FramePadding.x * 4.0f));
    ImGui::SliderFloat("Speed", &config_rewind.speed, 1.0f, 8.0f, "%.0fx");

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("How fast time goes back while rewinding.");
        ImGui::Text("At 2x, each second held rewinds two seconds of play.");
        ImGui::EndTooltip();
    }

    ImGui::SliderInt("Rate", &config_rewind.frames_per_snapshot, 1, REWIND_MAX_FRAMES_PER_SNAPSHOT, rate_format, flags);

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("How often a snapshot is taken while playing.");
        ImGui::Text("Fewer snapshots rewind further with the same memory.");
        ImGui::Text("Debug mode takes one every frame and every stop.");
        ImGui::EndTooltip();
    }

    if (ImGui::SliderInt("Memory", &steps, 1, max_steps, memory_format, flags))
        config_rewind.memory_mb = steps * REWIND_MEMORY_STEP_MB;

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The most memory rewind can use.");
        ImGui::Text("When it fills up, the oldest snapshots go.");
        ImGui::Text("Debug mode always uses %d MB.", REWIND_DEBUG_MEMORY_MB);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::Separator();

    int required = rewind_get_required_memory_mb();
    int used = (int)((rewind_get_memory_usage() + (512 * 1024)) / (1024 * 1024));

    if (!config_rewind.enabled)
        ImGui::TextColored(rewind_stopped_color, "Disabled");
    else if (required > 0)
        ImGui::TextColored(rewind_stopped_color, "Needs %d MB of memory", required);
    else
        ImGui::TextColored(rewind_recording_color, "%.1f s recorded%s, %d MB", rewind_get_recorded_seconds(),
            config_debug.debug ? " frame by frame" : "", used);
}

static void menu_drives(void)
{
    if (ImGui::BeginMenu("Drives"))
    {
        gui_in_use = true;
        GeardoxCore* core = emu_get_core();
        int floppy_drives = emu_is_empty() ? core->GetPendingMachineConfig().floppy_drives :
            core->GetMachineConfig().floppy_drives;

        gui_hard_disks_menu();

        if (floppy_drives > 0)
            gui_floppy_menu(floppy_drives);

        menu_cdrom();

        ImGui::EndMenu();
    }
}

static void menu_cdrom(void)
{
    if (!ImGui::BeginMenu("CD-ROM"))
        return;

    Media* media = emu_get_core()->GetMedia();
    bool loading = gui_is_rom_loading() || emu_is_media_loading();
    bool inserted = !loading && media->IsReady();
    bool can_insert = !loading;

    if (ImGui::MenuItem("Insert Image...", config_hotkeys[config_HotkeyIndex_OpenROM].str, false, can_insert))
    {
        open_rom = true;
    }

    if (ImGui::MenuItem("Insert Folder...", NULL, false, can_insert))
        gui_file_dialog_open_cdrom_folder();

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Inserts a folder as a data CD.\nIts files are read from the folder, not copied.\n"
            "The CD's label comes from the folder's name.");

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (ImGui::MenuItem("Insert Physical Disc...", NULL, false, can_insert))
    {
        open_physical_cdrom = true;
    }
#endif

    if (ImGui::MenuItem("Eject", NULL, false, inserted))
    {
        gui_action_eject_media();
    }

    int discs = emu_cdrom_playlist_get_count();

    if ((discs > 0) && ImGui::BeginMenu("Disc in Playlist", can_insert))
    {
        for (int i = 0; i < discs; i++)
        {
            ImGui::PushID(i);
            bool current = inserted && (i == emu_cdrom_playlist_get_index());

            if (ImGui::MenuItem(emu_cdrom_playlist_get_name(i), NULL, current) && !current)
                gui_load_playlist_disc(i);

            ImGui::PopID();
        }

        ImGui::EndMenu();
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Preload CD-ROM in RAM", "", &config_emulator.preload_cdrom))
    {
        emu_set_preload_cdrom(config_emulator.preload_cdrom);
    }

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("This option will preload all CD-ROM tracks in RAM.");
        ImGui::Text("Load a new CD-ROM image to apply changes.");
        ImGui::EndTooltip();
    }

    ImGui::Separator();

    if (loading)
        ImGui::TextDisabled("Loading...");
    else if (!inserted)
        ImGui::TextDisabled("Empty");
    else
    {
        const char* name = media->GetFileName();
        const char* path = media->GetFilePath();

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
        if (media->IsPhysicalCdRom())
            name = path = media->GetPhysicalCdRomDeviceId();
#endif

        ImGui::Text("%.32s%s", name, strlen(name) > 32 ? "..." : "");

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", path);
    }

    ImGui::Separator();

    if (ImGui::BeginMenu("Recent", can_insert))
    {
        for (int i = 0; i < config_max_recent_roms; i++)
        {
            if (config_emulator.recent_roms[i].length() > 0)
            {
                if (ImGui::MenuItem(config_emulator.recent_roms[i].c_str()))
                {
                    char media_path[4096];
                    strncpy_fit(media_path, config_emulator.recent_roms[i].c_str(), sizeof(media_path));

                    if (MediaFile::IsDirectory(media_path))
                        gui_load_cdrom_folder(media_path);
                    else
                        gui_load_rom(media_path);
                }
            }
        }

        ImGui::EndMenu();
    }

    ImGui::EndMenu();
}

static void draw_directory_tooltip(int option, const char* default_path, const char* custom, const char* about,
    bool media)
{
    if (!ImGui::IsItemHovered())
        return;

    ImGui::BeginTooltip();

    if (IsValidPointer(about))
        ImGui::Text("%s", about);

    switch ((Directory_Location)option)
    {
        case Directory_Location_Default:
            ImGui::Text("%s", default_path);
            break;
        case Directory_Location_ROM:
            if (!media)
                ImGui::Text("Next to each floppy or CHD image.");
            else if (emu_is_empty() || emu_get_content_folder().empty())
                ImGui::Text("A game's own folder in Save Files,\nor the folder of the CD, floppy or hard disk in use.");
            else
                ImGui::Text("%s", emu_get_content_folder().c_str());
            break;
        case Directory_Location_Custom:
            ImGui::Text("%s", custom);
            break;
    }

    ImGui::EndTooltip();
}

static bool draw_directory_menu(const char* id, const char* locations, int* option, const char* default_path,
    std::string* path, char* buffer, int buffer_size, bool* choose, const char* about, bool media)
{
    char combo_id[64];
    char path_id[64];
    snprintf(combo_id, sizeof(combo_id), "##%s_option", id);
    snprintf(path_id, sizeof(path_id), "##%s_path", id);

    ImGui::PushItemWidth(get_combo_items_width(locations));
    bool changed = ImGui::Combo(combo_id, option, locations);
    draw_directory_tooltip(*option, default_path, path->c_str(), about, media);
    ImGui::PopItemWidth();

    if ((Directory_Location)*option != Directory_Location_Custom)
        return changed;

    if (ImGui::MenuItem("Choose..."))
        *choose = true;

    ImGui::PushItemWidth(450);

    if (ImGui::InputText(path_id, buffer, buffer_size, ImGuiInputTextFlags_AutoSelectAll))
    {
        path->assign(buffer);
        changed = true;
    }

    ImGui::PopItemWidth();
    return changed;
}

static bool media_menu_actions_enabled(void)
{
    if (emu_is_empty())
        return false;

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (emu_get_core()->GetMedia()->HasPhysicalCdRomError())
        return false;
#endif

    return true;
}

static void menu_emulator(void)
{
    if (ImGui::BeginMenu("Emulator"))
    {
        gui_in_use = true;

        menu_machine();

        ImGui::Separator();

        if (ImGui::BeginMenu("Directories"))
        {
            if (ImGui::BeginMenu("Save States"))
            {
                if (draw_directory_menu("savestate", "Default Location\0With the Game or Disk\0Custom Location\0\0",
                    &config_emulator.savestates_dir_option, config_default_save_states_path,
                    &config_emulator.savestates_path, gui_savestates_path, IM_ARRAYSIZE(gui_savestates_path),
                    &choose_savestates_path, NULL, true))
                    update_savestates_data();

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Save Files"))
            {
                draw_directory_menu("savefiles", "Default Location\0Next to Each Image\0Custom Location\0\0",
                    &config_emulator.savefiles_dir_option, config_default_save_files_path,
                    &config_emulator.savefiles_path, gui_savefiles_path, IM_ARRAYSIZE(gui_savefiles_path),
                    &choose_savefiles_path,
                    "Games: each game's own folder, with its changes,\nsettings and key map.\n"
                    "Disks: working copies of floppies and CHD disks,\n"
                    "and the changes to folders and ZIPs attached as hard disks.\n"
                    "CMOS: each PC model's BIOS settings.\n"
                    "Key Maps: key maps made with no game open.\n"
                    "With Next to Each Image, only the working copies\ngo next to their image.", false);
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Screenshots"))
            {
                draw_directory_menu("screenshots", "Default Location\0With the Game or Disk\0Custom Location\0\0",
                    &config_emulator.screenshots_dir_option, config_default_screenshots_path,
                    &config_emulator.screenshots_path, gui_screenshots_path, IM_ARRAYSIZE(gui_screenshots_path),
                    &choose_screenshots_path, NULL, true);
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Video Recordings"))
            {
                draw_directory_menu("video_recordings", "Default Location\0With the Game or Disk\0Custom Location\0\0",
                    &config_emulator.video_recordings_dir_option, config_default_video_recordings_path,
                    &config_emulator.video_recordings_path, gui_video_recordings_path,
                    IM_ARRAYSIZE(gui_video_recordings_path), &choose_video_recordings_path, NULL, true);
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Power On at Startup", "", &config_emulator.power_on_startup);
        ImGui::MenuItem("Start Paused", "", &config_emulator.start_paused);
        ImGui::MenuItem("Pause When Inactive", "", &config_emulator.pause_when_inactive);

        if (ImGui::MenuItem("Allow Screen Saver", "", &config_emulator.allow_screensaver))
        {
            if (config_emulator.allow_screensaver)
                SDL_EnableScreenSaver();
            else
                SDL_DisableScreenSaver();
        }

        ImGui::Separator();

        //ImGui::MenuItem("Show Media Info", "", &config_emulator.show_info);

        if (ImGui::BeginMenu("Notifications"))
        {
            ImGui::MenuItem("Enabled", "", &config_emulator.show_notifications);

            if (ImGui::BeginMenu("Duration"))
            {
                ImGui::SliderInt("##notification_duration", &config_emulator.notification_duration, 3, 10, "Seconds = %d",
                    ImGuiSliderFlags_AlwaysClamp);
                ImGui::EndMenu();
            }

            if (ImGui::MenuItem("History..."))
                gui_notifications_open_history();

            ImGui::Separator();

            if (ImGui::BeginMenu("Drive Activity"))
            {
                ImGui::MenuItem("Enabled", "", &config_emulator.show_drive_activity);
                ImGui::Separator();
                ImGui::MenuItem("CD-ROM", "", &config_emulator.show_drive_activity_cdrom, config_emulator.show_drive_activity);
                ImGui::MenuItem("Hard Disk", "", &config_emulator.show_drive_activity_hard_disk, config_emulator.show_drive_activity);
                ImGui::MenuItem("Floppy", "", &config_emulator.show_drive_activity_floppy, config_emulator.show_drive_activity);
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Hotkeys"))
        {
            hotkey_configuration_menu(false);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Debug Hotkeys"))
        {
            hotkey_configuration_menu(true);
            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Single Instance", "", &config_debug.single_instance);

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("RESTART REQUIRED");
            ImGui::NewLine();
            ImGui::Text("When enabled, opening media while another instance is running");
            ImGui::Text("will send the media to the running instance instead of");
            ImGui::Text("starting a new one.");
            ImGui::EndTooltip();
        }

#if defined(_WIN32)
        if (ImGui::MenuItem("Associate .gdox Files"))
            gui_action_associate_files();

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Explorer opens .gdox files with this Geardox.exe.");
            ImGui::Text("Associate again after moving Geardox.");
            ImGui::EndTooltip();
        }
#endif

        ImGui::EndMenu();
    }
}

static void menu_machine(void)
{
    if (!ImGui::BeginMenu("Machine"))
        return;

    menu_settings = emu_game_get_machine();

    GeardoxCore* core = emu_get_core();
    bool running = !emu_is_empty();
    const GDOX_Machine_Config& machine = running ? core->GetMachineConfig() : core->GetPendingMachineConfig();
    const GDOX_Machine_Report& report = core->GetPendingMachineReport();
    const GDOX_Machine_Profile& profile = k_machine_profiles[core->GetPendingMachineConfig().model];
    bool changed = false;
    char summary[128];

    get_machine_summary(machine, summary, sizeof(summary));
    ImGui::TextDisabled("%s", summary);

    if (running && core->IsMachineConfigPending())
    {
        char pending[128];
        get_machine_summary(core->GetPendingMachineConfig(), pending, sizeof(pending));

        if (strcmp(pending, summary) != 0)
            ImGui::TextDisabled("After reset: %s", pending);
    }

    if (emu_game_is_open())
        ImGui::TextColored(machine_game_color, "Changes apply to %s only", emu_game_get_name());

    for (int i = 0; i < report.warning_count; i++)
        ImGui::TextColored(machine_warning_color, "%s", report.warnings[i]);

    ImGui::Separator();

    if (menu_machine_model())
        changed = true;

    if (menu_machine_cpu_speed(profile))
        changed = true;

    if (menu_machine_ram(profile))
        changed = true;

    if (menu_machine_fpu(profile))
        changed = true;

    if (menu_machine_prefetch(profile))
        changed = true;

    ImGui::Separator();

    if (menu_machine_video())
        changed = true;

    if (menu_machine_sound())
        changed = true;

    if (menu_machine_mouse())
        changed = true;

    if (menu_machine_network())
        changed = true;

    if (menu_machine_serial_ports())
        changed = true;

    ImGui::Separator();

    if (menu_machine_floppy(0))
        changed = true;

    if (menu_machine_floppy(1))
        changed = true;

    ImGui::BeginDisabled(emu_game_is_open());

    if (menu_machine_cdrom_drive())
        changed = true;

    ImGui::EndDisabled();

    if (menu_machine_cdrom_speed())
        changed = true;

    if (menu_machine_drive_timing())
        changed = true;

    ImGui::Separator();

    menu_machine_hardware(core->GetPendingMachineConfig());

    ImGui::Separator();

    bool turbo = core->IsTurbo();
    int turbo_source = emu_game_get_source("machine", "turbo");
    bool pushed = gui_push_game_source_color(turbo_source);

    if (ImGui::MenuItem("Turbo", config_hotkeys[config_HotkeyIndex_Turbo].str, &turbo))
    {
        gui_action_turbo(turbo);
        menu_settings->turbo = turbo;

        if (emu_game_is_open())
            emu_game_apply_machine();
    }

    if (pushed)
        ImGui::PopStyleColor();

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The board's Turbo button. Applies immediately.");
        ImGui::Text("Off runs the CPU at a third of its clock.");
        ImGui::Text("Use it for games that run too fast.");
        gui_draw_game_source_tooltip(turbo_source);

        if (emu_game_is_open())
            ImGui::Text("The hotkey's change isn't saved.");

        ImGui::EndTooltip();
    }

    if (ImGui::MenuItem("BIOS Boot Menu", "", &config_emulator.bios_boot_menu))
        emu_apply_bios_settings();

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Esc opens the BIOS boot menu at each boot.\nThe prompt waits 2.5 seconds.\n"
            "Reset the emulator to apply changes.");

#if !defined(GDOX_DISABLE_DYNAREC)

    if (ImGui::MenuItem("CPU Dynarec", "", &config_emulator.dynarec))
        emu_set_dynarec(config_emulator.dynarec);

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Dynamic recompilation: most games run faster.");
        ImGui::Text("A few run slower.");
        ImGui::Text("Breakpoints, traces and profiles use the interpreter.");

        if (config_emulator.dynarec && !emu_is_dynarec_enabled())
            ImGui::TextColored(red, "Unavailable here: the interpreter runs.");

        ImGui::EndTooltip();
    }
#endif

    if (changed)
        emu_apply_machine_settings();

    if (running && core->IsMachineConfigPending())
    {
        ImGui::Separator();

        if (ImGui::MenuItem("Reset to Apply Changes"))
            gui_action_reset();
    }

    ImGui::EndMenu();
}

static bool menu_machine_model(void)
{
    int source = emu_game_get_source("machine", "model");

    if (!begin_game_menu("Model", source))
        return false;

    bool changed = false;
    float name_width = 0.0f;
    float cpu_width = 0.0f;
    char cpu[64];
    char preview[64];
    char game_default[96];
    int base = emu_game_get_base_machine()->model;
    I386_Dynarec_Info dynarec;
    emu_get_core()->GetI386()->GetDynarecInfo(dynarec);

    for (int i = 0; i < GDOX_MACHINE_RELEASE_ORDER_COUNT; i++)
    {
        const GDOX_Machine_Profile& profile = k_machine_profiles[k_machine_release_order[i]];
        snprintf(cpu, sizeof(cpu), "%s %d MHz%s", k_machine_cpus[profile.cpu].name, (int)(profile.cpu_clock_rate / 1000000),
            !dynarec.available && (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0 ? ", needs dynarec" : "");
        name_width = MAX(name_width, ImGui::CalcTextSize(profile.name).x);
        cpu_width = MAX(cpu_width, ImGui::CalcTextSize(cpu).x);
    }

    float cpu_column = name_width + ImGui::GetStyle().ItemSpacing.x * 4.0f;

    snprintf(preview, sizeof(preview), "%s", k_machine_profiles[menu_settings->model].name);
    get_game_default_label(k_machine_profiles[base].name, game_default, sizeof(game_default));
    float text_width = MAX(ImGui::CalcTextSize(preview).x, ImGui::CalcTextSize(game_default).x);

    ImGui::PushItemWidth(gui_get_combo_width(MAX(cpu_column + cpu_width, text_width)));

    if (begin_game_combo("##machine_model", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->model = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_MACHINE_RELEASE_ORDER_COUNT; i++)
        {
            GDOX_Machine_Model model = k_machine_release_order[i];
            const GDOX_Machine_Profile& profile = k_machine_profiles[model];
            snprintf(cpu, sizeof(cpu), "%s %d MHz%s", k_machine_cpus[profile.cpu].name,
                (int)(profile.cpu_clock_rate / 1000000),
                !dynarec.available && (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0 ? ", needs dynarec" : "");

            ImGui::BeginDisabled(!profile.emulated);

            if (ImGui::Selectable(profile.name, menu_settings->model == model))
            {
                menu_settings->model = model;
                changed = true;
            }

            bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            ImGui::SameLine(cpu_column);
            ImGui::TextDisabled("%s", cpu);
            ImGui::EndDisabled();

            if (hovered)
                draw_machine_profile_tooltip(model);
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The 486DX2-66 suits most 1990-1995 games.");
        ImGui::Text("Too fast? Pick a 386 or turn Turbo off.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_cpu_speed(const GDOX_Machine_Profile& profile)
{
    int source = emu_game_get_source("machine", "cpu_mhz");

    if (!begin_game_menu("CPU Speed", source))
        return false;

    bool changed = false;
    int original = (int)(profile.cpu_clock_rate / 1000000);
    int in_use = (int)(emu_get_core()->GetPendingMachineConfig().cpu_clock_rate / 1000000);
    int base = emu_game_get_base_machine()->cpu_mhz;
    float text_width = 0.0f;
    char labels[GDOX_MACHINE_CPU_SPEED_COUNT][32];
    char auto_label[32];
    char base_label[32];
    char game_default[64];
    snprintf(auto_label, sizeof(auto_label), "Model Default (%d MHz)", menu_settings->cpu_mhz == GDOX_MACHINE_AUTO ? in_use : original);
    snprintf(base_label, sizeof(base_label), "%d MHz", base == GDOX_MACHINE_AUTO ? original : base);
    get_game_default_label(base_label, game_default, sizeof(game_default));
    const char* preview = auto_label;
    text_width = MAX(ImGui::CalcTextSize(auto_label).x, ImGui::CalcTextSize(game_default).x);

    for (int i = 0; i < GDOX_MACHINE_CPU_SPEED_COUNT; i++)
    {
        int speed = k_machine_cpu_speeds_mhz[i];
        snprintf(labels[i], sizeof(labels[i]), speed == original ? "%d MHz (Original)" : "%d MHz", speed);
        text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);

        if (speed == menu_settings->cpu_mhz)
            preview = labels[i];
    }

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_cpu_speed", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->cpu_mhz = base;
            changed = true;
        }

        if (ImGui::Selectable(auto_label, menu_settings->cpu_mhz == GDOX_MACHINE_AUTO))
        {
            menu_settings->cpu_mhz = GDOX_MACHINE_AUTO;
            changed = true;
        }

        ImGui::Separator();

        for (int i = 0; i < GDOX_MACHINE_CPU_SPEED_COUNT; i++)
        {
            if (ImGui::Selectable(labels[i], menu_settings->cpu_mhz == k_machine_cpu_speeds_mhz[i]))
            {
                menu_settings->cpu_mhz = k_machine_cpu_speeds_mhz[i];
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Model Default: the model's original clock.");
        ImGui::Text("Devices keep their real timing at any speed.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_ram(const GDOX_Machine_Profile& profile)
{
    int source = emu_game_get_source("machine", "ram_mb");
    int base = emu_game_get_base_machine()->ram_mb;

    if ((source == Emu_Game_Source_User) && (base != config_machine.ram_mb))
        source = Emu_Game_Source_Descriptor;

    if (!begin_game_menu("Main RAM", source))
        return false;

    GeardoxCore* core = emu_get_core();
    bool changed = false;
    int in_use = (int)(core->GetPendingMachineConfig().ram_size / (1024 * 1024));
    float text_width = 0.0f;
    char labels[GDOX_MACHINE_RAM_SIZE_COUNT][32];
    char preview[96] = "";
    char base_label[32];
    char game_default[64];
    snprintf(base_label, sizeof(base_label), "%d MB", base);
    get_game_default_label(base_label, game_default, sizeof(game_default));
    text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_MACHINE_RAM_SIZE_COUNT; i++)
    {
        int size = k_machine_ram_sizes_mb[i];
        snprintf(labels[i], sizeof(labels[i]), size == k_machine_default_ram_mb ? "%d MB (Default)" : "%d MB", size);
        text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);

        if (size == menu_settings->ram_mb)
            snprintf(preview, sizeof(preview), "%s", labels[i]);
    }

    if (menu_settings->ram_mb != in_use)
        snprintf(preview, sizeof(preview), "%d MB, %d MB on the %s", menu_settings->ram_mb, in_use, profile.name);

    ImGui::PushItemWidth(gui_get_combo_width(MAX(text_width, ImGui::CalcTextSize(preview).x)));

    if (begin_game_combo("##machine_ram", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->ram_mb = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_MACHINE_RAM_SIZE_COUNT; i++)
        {
            if (ImGui::Selectable(labels[i], menu_settings->ram_mb == k_machine_ram_sizes_mb[i]))
            {
                menu_settings->ram_mb = k_machine_ram_sizes_mb[i];
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("8 MB runs nearly every DOS game.");
        ImGui::Text("Unsupported sizes round up.");
        ImGui::Text("Save states and rewind grow with it.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static const char* const k_floppy_labels[GDOX_FLOPPY_TYPE_COUNT] =
{
    "Auto", "360 KB 5.25", "1.2 MB 5.25", "720 KB 3.5", "1.44 MB 3.5", "2.88 MB 3.5"
};

static bool menu_machine_prefetch(const GDOX_Machine_Profile& profile)
{
    int source = emu_game_get_source("machine", "prefetch");
    bool prefetch = menu_settings->prefetch;
    bool changed = false;
    bool pushed = gui_push_game_source_color(source);

    if (ImGui::MenuItem("Prefetch Queue", "", &prefetch, k_machine_cpus[profile.cpu].family < 5))
    {
        menu_settings->prefetch = prefetch;
        changed = true;
    }

    if (pushed)
        ImGui::PopStyleColor();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("Runs code a game has just overwritten, as real");
        ImGui::Text("386s and 486s do. A few old games need it.");
        ImGui::Text("Not on Pentium machines. Reset to apply.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    return changed;
}

static bool menu_machine_floppy(int drive)
{
    int source = emu_game_get_source("machine", drive == 0 ? "floppy_a_type" : "floppy_b_type");

    if (!begin_game_menu(drive == 0 ? "Floppy A" : "Floppy B", source))
        return false;

    bool changed = false;
    int& type = menu_settings->floppy_type[drive];
    int base = emu_game_get_base_machine()->floppy_type[drive];
    char game_default[64];
    get_game_default_label(k_floppy_labels[base], game_default, sizeof(game_default));

    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_FLOPPY_TYPE_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_floppy_labels[i]).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo(drive == 0 ? "##machine_floppy_a" : "##machine_floppy_b", k_floppy_labels[type], source))
    {
        if (game_default_item(game_default, source))
        {
            type = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_FLOPPY_TYPE_COUNT; i++)
        {
            if (ImGui::Selectable(k_floppy_labels[i], type == i))
            {
                type = i;
                changed = true;
            }

            if (i == 0)
                ImGui::Separator();
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Auto: the smallest drive for the disk at power on.");
        ImGui::Text("A 720 KB disk gets a 1.44 MB drive, which reads both.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_sound(void)
{
    int source = emu_game_get_source("sound", "card");
    int mpu_source = emu_game_get_source("sound", "mpu");
    int toggle_source = MAX(emu_game_get_source("sound", "gus"), emu_game_get_source("sound", "dss"));
    int resource_source = MAX(emu_game_get_source("sound", "irq"), emu_game_get_source("sound", "dma"));

    if (!begin_game_menu("Sound Card", MAX(MAX(source, toggle_source), MAX(mpu_source, resource_source))))
        return false;

    bool changed = false;
    int& card = menu_settings->sound_card;
    const config_Machine* base = emu_game_get_base_machine();
    char game_default[64];
    get_game_default_label(k_sound_cards[base->sound_card].name, game_default, sizeof(game_default));

    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_SOUND_CARD_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_sound_cards[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_sound_card", k_sound_cards[card].name, source))
    {
        if (game_default_item(game_default, source))
        {
            card = base->sound_card;
            changed = true;
        }

        for (int i = 0; i < GDOX_SOUND_CARD_COUNT; i++)
        {
            if (ImGui::Selectable(k_sound_cards[i].name, card == i))
            {
                card = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Games detect the card.");
        ImGui::Text("The Sound Blaster 16 suits nearly every game.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::Separator();

    if (menu_machine_sound_resource("IRQ", "##machine_sound_irq", "irq", k_sound_card_irqs, &menu_settings->sound_irq,
        base->sound_irq, k_sound_cards[card].dsp_major != 0))
        changed = true;

    if (menu_machine_sound_resource("DMA", "##machine_sound_dma", "dma", k_sound_card_dmas, &menu_settings->sound_dma,
        base->sound_dma, k_sound_cards[card].dsp_major != 0))
        changed = true;

    ImGui::Separator();

    if (menu_machine_sound_mpu(card))
        changed = true;

    if (menu_machine_sound_toggle("Gravis UltraSound", "gus", "At 240h. Reset to apply.", &menu_settings->gus))
        changed = true;

    if (menu_machine_sound_toggle("Disney Sound Source", "dss", "On LPT1, or LPT2 with a Hercules card. Reset to apply.",
        &menu_settings->dss))
        changed = true;

    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_sound_toggle(const char* name, const char* key, const char* tooltip, bool* setting)
{
    int source = emu_game_get_source("sound", key);
    bool pushed = gui_push_game_source_color(source);
    bool changed = ImGui::MenuItem(name, "", setting);

    if (pushed)
        ImGui::PopStyleColor();

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("%s", tooltip);
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    return changed;
}

static bool menu_machine_sound_mpu(int card)
{
    int source = emu_game_get_source("sound", "mpu");

    if (!begin_game_menu("MPU-401", source))
        return false;

    static const char* const k_mpu_modes[GDOX_MPU_MODE_COUNT] = { "Off", "Intelligent", "UART Only" };
    static const int k_mpu_order[GDOX_MPU_MODE_COUNT] = { GDOX_MPU_INTELLIGENT, GDOX_MPU_UART, GDOX_MPU_OFF };

    bool changed = false;
    int mode = CLAMP(menu_settings->mpu, 0, GDOX_MPU_MODE_COUNT - 1);
    int base = CLAMP(emu_game_get_base_machine()->mpu, 0, GDOX_MPU_MODE_COUNT - 1);
    char game_default[64];
    get_game_default_label(k_mpu_modes[base], game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_MPU_MODE_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_mpu_modes[i]).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_sound_mpu", k_mpu_modes[mode], source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->mpu = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_MPU_MODE_COUNT; i++)
        {
            int item = k_mpu_order[i];

            if (ImGui::Selectable(k_mpu_modes[item], mode == item))
            {
                menu_settings->mpu = item;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();

        if (k_sound_cards[card].mpu)
            ImGui::Text("The card's MIDI port at 330h, on its IRQ.");
        else
            ImGui::Text("A separate MPU-401 at 330h, on IRQ 2 (9).");

        ImGui::Text("Intelligent has the MPU-401's own sequencer, which older MT-32 games need.");
        ImGui::Text("UART Only is the plain MIDI port most later games use.");
        ImGui::Text("Music goes to Audio > MIDI Out.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_sound_resource(const char* name, const char* id, const char* key, const u8* values, int* setting,
    int base, bool enabled)
{
    int source = emu_game_get_source("sound", key);

    if (!begin_game_menu(name, source, enabled))
        return false;

    bool changed = false;
    char labels[2][16];
    char base_label[16];
    char game_default[48];
    int selected = 0;
    snprintf(base_label, sizeof(base_label), "%s %d", name, base);
    get_game_default_label(base_label, game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < 2; i++)
    {
        snprintf(labels[i], sizeof(labels[i]), "%s %d", name, values[i]);
        text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);

        if (*setting == values[i])
            selected = i;
    }

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo(id, labels[selected], source))
    {
        if (game_default_item(game_default, source))
        {
            *setting = base;
            changed = true;
        }

        for (int i = 0; i < 2; i++)
        {
            if (ImGui::Selectable(labels[i], selected == i))
            {
                *setting = values[i];
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("For older games that need a fixed IRQ or DMA.");
        ImGui::Text("The built-in disks' BLASTER line isn't updated.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_video(void)
{
    int source = emu_game_get_source("machine", "video");
    int voodoo_source = emu_game_get_source("machine", "voodoo");

    if (!begin_game_menu("Video Card", MAX(source, voodoo_source)))
        return false;

    bool changed = false;
    int& card = menu_settings->video_card;
    const GDOX_Machine_Profile& profile = k_machine_profiles[emu_get_core()->GetPendingMachineConfig().model];
    bool local_bus = (profile.features & GDOX_MACHINE_FEATURE_LOCAL_BUS) != 0;
    bool pci = (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0;
    int model_card = pci ? GDOX_VIDEO_CARD_GD5446 : local_bus ? GDOX_VIDEO_CARD_GD5428_VLB : GDOX_VIDEO_CARD_GD5428;
    int base = emu_game_get_base_machine()->video_card;
    char default_label[64];
    char game_default[96];
    snprintf(default_label, sizeof(default_label), "Model Default (%s)", k_video_cards[model_card].name);
    get_game_default_label(k_video_cards[base == GDOX_MACHINE_AUTO ? model_card : base].name, game_default,
        sizeof(game_default));
    const char* preview = card == GDOX_MACHINE_AUTO ? default_label : k_video_cards[card].name;

    float text_width = MAX(ImGui::CalcTextSize(default_label).x, ImGui::CalcTextSize(game_default).x);

    for (int i = 0; i < GDOX_VIDEO_CARD_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_video_cards[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_video_card", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            card = base;
            changed = true;
        }

        if (ImGui::Selectable(default_label, card == GDOX_MACHINE_AUTO))
        {
            card = GDOX_MACHINE_AUTO;
            changed = true;
        }

        ImGui::Separator();

        for (int i = 0; i < GDOX_VIDEO_CARD_COUNT; i++)
        {
            if (ImGui::Selectable(k_video_cards[i].name, card == i))
            {
                card = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Model Default: a Cirrus Logic GD5446 on Pentiums.");
        ImGui::Text("A GD5428 on the VL-Bus on 486s, on ISA on 386s.");
        ImGui::Text("Without the card's slot, the ISA card is used.");
        ImGui::Text("The IBM CGA and EGA: 8-bit cards for older games.");
        ImGui::Text("Hercules: monochrome, for games that support it.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::Separator();

    int& voodoo = menu_settings->voodoo;
    bool program = emu_game_is_open() && emu_game_get_disk()->IsVoodooChosen();
    text_width = 0.0f;
    get_game_default_label(k_voodoo_cards[emu_game_get_base_machine()->voodoo], game_default, sizeof(game_default));

    for (int i = 0; i < GDOX_VOODOO_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_voodoo_cards[i]).x);

    ImGui::PushItemWidth(gui_get_combo_width(MAX(text_width, ImGui::CalcTextSize(game_default).x)));
    ImGui::BeginDisabled(!pci);

    if (begin_game_combo("##machine_voodoo", k_voodoo_cards[pci ? voodoo : (int)GDOX_VOODOO_NONE], voodoo_source))
    {
        if (game_default_item(game_default, voodoo_source))
        {
            voodoo = emu_game_get_base_machine()->voodoo;
            changed = true;
        }

        for (int i = 0; i < GDOX_VOODOO_COUNT; i++)
        {
            if (ImGui::Selectable(k_voodoo_cards[i], voodoo == i,
                program && (i == GDOX_VOODOO_NONE) ? ImGuiSelectableFlags_Disabled : 0))
            {
                voodoo = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("One or two extra PCI cards for 3D games.");
        ImGui::Text("Voodoo Graphics: 4 MB. Voodoo2: 12 MB and faster.");
        ImGui::Text("Voodoo2 SLI: two cards, for 800x600 and 1024x768.");
        ImGui::Text("Some games only know the Voodoo Graphics.");
        ImGui::Text("Pentium machines only. Reset to apply.");

        if (program)
            ImGui::Text("On for the 3dfx program in Game > Boot To.");

        gui_draw_game_source_tooltip(voodoo_source);
        ImGui::EndTooltip();
    }

    ImGui::EndDisabled();
    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_network(void)
{
    int source = emu_game_get_source("network", "card");
    int resource_source = MAX(emu_game_get_source("network", "port"), emu_game_get_source("network", "irq"));

    if (!begin_game_menu("Network Card", MAX(source, resource_source)))
        return false;

    static const char* const k_cards[GDOX_NETWORK_CARD_COUNT] = { "None", "NE2000 (ISA)" };
    static const int k_card_values[GDOX_NETWORK_CARD_COUNT] = { GDOX_NETWORK_CARD_NONE, GDOX_NETWORK_CARD_NE2000 };
    static const int k_bases[4] = { 0x300, 0x320, 0x340, 0x360 };
    static const char* const k_base_labels[4] = { "300h", "320h, may share 330h with the MPU-401", "340h",
        "360h, shares 376h with IDE and 378h with the parallel port" };
    static const int k_irqs[8] = { 10, 11, 3, 4, 5, 9, 12, 15 };
    static const char* const k_irq_labels[8] = { "IRQ 10", "IRQ 11", "IRQ 3, shared with COM2", "IRQ 4, shared with COM1",
        "IRQ 5, may be shared with the sound card", "IRQ 9, may be shared with video or the MPU-401",
        "IRQ 12, may be shared with the PS/2 mouse", "IRQ 15, shared with IDE" };

    const config_Machine* base = emu_game_get_base_machine();
    bool changed = false;

    if (menu_machine_network_choice(NULL, "##machine_network_card", "card", GDOX_NETWORK_CARD_COUNT, k_card_values,
        k_cards, &menu_settings->network_card, base->network_card, true))
        changed = true;

    ImGui::Separator();

    bool card = menu_settings->network_card != GDOX_NETWORK_CARD_NONE;

    if (menu_machine_network_choice("Port", "##machine_network_port", "port", 4, k_bases, k_base_labels,
        &menu_settings->network_base, base->network_base, card))
        changed = true;

    if (menu_machine_network_choice("IRQ", "##machine_network_irq", "irq", 8, k_irqs, k_irq_labels,
        &menu_settings->network_irq, base->network_irq, card))
        changed = true;

    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_serial_ports(void)
{
    int source = MAX(emu_game_get_source("network", "com1"), emu_game_get_source("network", "com2"));

    if (!begin_game_menu("Serial Ports", source))
        return false;

    static const int k_links[SERIAL_LINK_KIND_COUNT] = { SERIAL_LINK_NONE, SERIAL_LINK_NULL_MODEM, SERIAL_LINK_MODEM };
    static const char* const k_link_labels[SERIAL_LINK_KIND_COUNT] = { "None", "Null Modem", "Modem" };
    static const char* const k_names[2] = { "COM1", "COM2" };
    static const char* const k_ids[2] = { "##machine_com1", "##machine_com2" };
    static const char* const k_keys[2] = { "com1", "com2" };
    const config_Machine* base = emu_game_get_base_machine();
    bool changed = false;

    for (int i = 0; i < 2; i++)
    {
        if ((i == 0) && (menu_settings->mouse == GDOX_MOUSE_SERIAL))
        {
            ImGui::BeginDisabled();
            ImGui::MenuItem("COM1", "Serial Mouse");
            ImGui::EndDisabled();
            continue;
        }

        if (menu_machine_network_choice(k_names[i], k_ids[i], k_keys[i], SERIAL_LINK_KIND_COUNT, k_links, k_link_labels,
            &menu_settings->com_link[i], base->com_link[i], true))
            changed = true;
    }

    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_network_choice(const char* name, const char* id, const char* key, int count, const int* values,
    const char* const* labels, int* setting, int base, bool enabled)
{
    int source = emu_game_get_source("network", key);

    if (IsValidPointer(name) && !begin_game_menu(name, source, enabled))
        return false;

    bool changed = false;
    int selected = 0;
    int base_index = 0;

    for (int i = 0; i < count; i++)
    {
        if (*setting == values[i])
            selected = i;

        if (base == values[i])
            base_index = i;
    }

    char game_default[96];
    get_game_default_label(labels[base_index], game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < count; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo(id, labels[selected], source))
    {
        if (game_default_item(game_default, source))
        {
            *setting = base;
            changed = true;
        }

        for (int i = 0; i < count; i++)
        {
            if (ImGui::Selectable(labels[i], selected == i))
            {
                *setting = values[i];
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        if (strncmp(key, "com", 3) == 0)
        {
            ImGui::Text("Null Modem reaches the same port of the other machine in a session of two.");
            ImGui::Text("Modem answers AT commands and dials the session's machines by their number.");
        }
        else
        {
            ImGui::Text("Network > Host Session or Join Session connects the card to other machines.");
            ImGui::Text("The disks Geardox makes load its DOS drivers at this port and IRQ.");
        }

        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();

    if (IsValidPointer(name))
        ImGui::EndMenu();

    return changed;
}

static bool menu_machine_mouse(void)
{
    int source = emu_game_get_source("input", "mouse");

    if (!begin_game_menu("Mouse", source))
        return false;

    bool changed = false;
    int mouse = CLAMP(menu_settings->mouse, 0, GDOX_MOUSE_TYPE_COUNT - 1);
    int base = CLAMP(emu_game_get_base_machine()->mouse, 0, GDOX_MOUSE_TYPE_COUNT - 1);
    char game_default[64];
    get_game_default_label(k_mice[base].name, game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_MOUSE_TYPE_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_mice[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_mouse", k_mice[mouse].name, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->mouse = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_MOUSE_TYPE_COUNT; i++)
        {
            if (ImGui::Selectable(k_mice[i].name, mouse == i))
            {
                menu_settings->mouse = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("PS/2: up to 200 reports/s, COM ports stay free.");
        ImGui::Text("Serial: a Microsoft mouse on COM1, as on 1989 PCs.");
        ImGui::Text("DOS mouse drivers detect either.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_cdrom_drive(void)
{
    if (!ImGui::BeginMenu("CD-ROM Drive"))
        return false;

    bool changed = false;
    int cdrom = CLAMP(menu_settings->cdrom, 0, GDOX_CDROM_POSITION_COUNT - 1);
    float text_width = 0.0f;

    for (int i = 0; i < GDOX_CDROM_POSITION_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_cdrom_positions[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (ImGui::BeginCombo("##machine_cdrom_drive", k_cdrom_positions[cdrom].name))
    {
        for (int i = 0; i < GDOX_CDROM_POSITION_COUNT; i++)
        {
            if (ImGui::Selectable(k_cdrom_positions[i].name, cdrom == i))
            {
                menu_settings->cdrom = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The ATAPI drive's IDE position.");
        ImGui::Text("Hard disks can't use it.");
        ImGui::Text("Secondary Master: hard disks keep the primary channel.");
        ImGui::Text("Primary Slave: as on 1994 single-channel PCs.");
        ImGui::Text("Reset the emulator to apply changes.");
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_drive_timing(void)
{
    int source = emu_game_get_source("machine", "drive_timing");

    if (!begin_game_menu("Drive Timing", source))
        return false;

    bool changed = false;
    int timing = menu_settings->drive_timing < GDOX_DRIVE_TIMING_COUNT ? menu_settings->drive_timing : GDOX_MACHINE_AUTO;
    int base = emu_game_get_base_machine()->drive_timing;
    base = base < GDOX_DRIVE_TIMING_COUNT ? base : GDOX_MACHINE_AUTO;
    char game_default[64];
    get_game_default_label(base < 0 ? "Auto" : k_drive_timings[base].name, game_default, sizeof(game_default));
    float text_width = MAX(ImGui::CalcTextSize("Auto").x, ImGui::CalcTextSize(game_default).x);

    for (int i = 0; i < GDOX_DRIVE_TIMING_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_drive_timings[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_drive_timing", timing < 0 ? "Auto" : k_drive_timings[timing].name, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->drive_timing = base;
            changed = true;
        }

        if (ImGui::Selectable("Auto", timing < 0))
        {
            menu_settings->drive_timing = GDOX_MACHINE_AUTO;
            changed = true;
        }

        for (int i = 0; i < GDOX_DRIVE_TIMING_COUNT; i++)
        {
            if (ImGui::Selectable(k_drive_timings[i].name, timing == i))
            {
                menu_settings->drive_timing = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Seek, rotation and spin-up times of all drives.");
        ImGui::Text("Auto: fast for games, real otherwise.");
        ImGui::Text("Transfer rates are unaffected.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_cdrom_speed(void)
{
    int source = emu_game_get_source("machine", "cdrom_speed");

    if (!begin_game_menu("CD-ROM Speed", source))
        return false;

    bool changed = false;
    int speed = CLAMP(menu_settings->cdrom_speed, 0, GDOX_CDROM_SPEED_COUNT - 1);
    int base = CLAMP(emu_game_get_base_machine()->cdrom_speed, 0, GDOX_CDROM_SPEED_COUNT - 1);
    char game_default[64];
    get_game_default_label(k_cdrom_speeds[base].name, game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_CDROM_SPEED_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_cdrom_speeds[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##machine_cdrom_speed", k_cdrom_speeds[speed].name, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->cdrom_speed = base;
            changed = true;
        }

        for (int i = 0; i < GDOX_CDROM_SPEED_COUNT; i++)
        {
            if (ImGui::Selectable(k_cdrom_speeds[i].name, speed == i))
            {
                menu_settings->cdrom_speed = i;
                changed = true;
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The disc's spin speed: sets seek and read times.");
        ImGui::Text("Games that stream from the disc may need 4x or more.");
        ImGui::Text("Reset the emulator to apply changes.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();

    ImGui::EndMenu();
    return changed;
}

static bool menu_machine_fpu(const GDOX_Machine_Profile& profile)
{
    int source = emu_game_get_source("machine", "fpu");

    if (!begin_game_menu("FPU", source))
        return false;

    bool changed = false;
    bool in_use = emu_get_core()->GetPendingMachineConfig().fpu;
    bool integrated = profile.fpu == GDOX_MACHINE_FPU_INTEGRATED;
    int base = emu_game_get_base_machine()->fpu != 0 ? 1 : 0;
    char labels[2][64];
    char preview[96];
    char game_default[96];
    snprintf(labels[0], sizeof(labels[0]), "None");
    snprintf(labels[1], sizeof(labels[1]), "%s (Default)", get_machine_fpu_name(profile.cpu));
    get_game_default_label(base != 0 ? get_machine_fpu_name(profile.cpu) : labels[0], game_default, sizeof(game_default));
    snprintf(preview, sizeof(preview), "%s", integrated ? get_machine_fpu_name(profile.cpu) :
        labels[menu_settings->fpu != 0 ? 1 : 0]);

    if (!integrated && (menu_settings->fpu != 0) && !in_use)
        snprintf(preview, sizeof(preview), "%s, none on the %s", labels[1], profile.name);

    float text_width = MAX(MAX(ImGui::CalcTextSize(labels[1]).x, ImGui::CalcTextSize(preview).x),
        ImGui::CalcTextSize(game_default).x);
    ImGui::PushItemWidth(gui_get_combo_width(text_width));
    ImGui::BeginDisabled(integrated);

    if (begin_game_combo("##machine_fpu", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            menu_settings->fpu = base;
            changed = true;
        }

        if (ImGui::Selectable(labels[1], menu_settings->fpu != 0))
        {
            menu_settings->fpu = 1;
            changed = true;
        }

        if (ImGui::Selectable(labels[0], menu_settings->fpu == 0))
        {
            menu_settings->fpu = 0;
            changed = true;
        }

        ImGui::EndCombo();
    }

    ImGui::EndDisabled();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();

        if (integrated)
            ImGui::Text("The %s has its FPU built in.", k_machine_cpus[profile.cpu].name);
        else
        {
            ImGui::Text("An 80387 in the 386's socket.");
            ImGui::Text("A few games need one.");
            ImGui::Text("Some behave differently with one.");
            ImGui::Text("Reset the emulator to apply changes.");
            gui_draw_game_source_tooltip(source);
        }

        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
    return changed;
}

static ImVec4 get_game_source_color(int source)
{
    if (source == Emu_Game_Source_Change)
        return machine_game_color;

    return emu_game_is_from_database() ? machine_database_color : machine_descriptor_color;
}

static bool begin_game_menu(const char* label, int source, bool enabled)
{
    bool pushed = gui_push_game_source_color(source);
    bool open = ImGui::BeginMenu(label, enabled);

    if (pushed)
        ImGui::PopStyleColor();

    return open;
}

static bool begin_game_combo(const char* id, const char* preview, int source)
{
    bool pushed = gui_push_game_source_color(source);
    bool open = ImGui::BeginCombo(id, preview);

    if (pushed)
        ImGui::PopStyleColor();

    return open;
}

static void get_game_default_label(const char* value, char* label, size_t label_size)
{
    if (emu_game_is_open())
        snprintf(label, label_size, "Game Default (%s)", value);
    else
        label[0] = 0;
}

static bool game_default_item(const char* label, int source)
{
    if (label[0] == 0)
        return false;

    bool selected = ImGui::Selectable(label, source != Emu_Game_Source_Change);
    ImGui::Separator();
    return selected;
}

static const char* get_machine_fpu_text(const GDOX_Machine_Profile& profile)
{
    if (profile.fpu == GDOX_MACHINE_FPU_INTEGRATED)
        return "integrated";

    if (profile.fpu == GDOX_MACHINE_FPU_NONE)
        return "none, no socket";

    return profile.cpu == GDOX_MACHINE_CPU_80486SX ? "487SX, optional" : "80387, optional";
}

static void menu_machine_hardware(const GDOX_Machine_Config& config)
{
    if (!ImGui::BeginMenu("Summary"))
        return;

    char hardware[1024];
    get_machine_hardware(config, hardware, sizeof(hardware));
    ImVec2 size = ImGui::CalcTextSize(hardware);
    ImVec2 padding = ImGui::GetStyle().FramePadding;

    ImGui::InputTextMultiline("##hardware", hardware, sizeof(hardware),
        ImVec2(size.x + (padding.x * 2.0f), size.y + (padding.y * 2.0f)), ImGuiInputTextFlags_ReadOnly);

    ImGui::EndMenu();
}

static void get_machine_hardware(const GDOX_Machine_Config& config, char* text, size_t text_size)
{
    const GDOX_Machine_Profile& profile = k_machine_profiles[config.model];
    const GDOX_Video_Card_Info& video = k_video_cards[config.video_card];
    const GDOX_Sound_Card_Info& sound = k_sound_cards[config.sound_card];
    char fpu[48];
    char sound_text[128];
    char cdrom[48];
    char floppies[48] = "";

    if (profile.fpu == GDOX_MACHINE_FPU_INTEGRATED)
        snprintf(fpu, sizeof(fpu), "integrated");
    else if (profile.fpu == GDOX_MACHINE_FPU_NONE)
        snprintf(fpu, sizeof(fpu), "none, no socket");
    else
        snprintf(fpu, sizeof(fpu), "%s, %s", get_machine_fpu_name(config.cpu), config.fpu ? "fitted" : "socket empty");

    const char* fm = sound.opl3 ? "OPL3" : sound.opl_chips > 1 ? "two OPL2" : "OPL2";

    if (config.sound_card == GDOX_SOUND_CARD_NONE)
        snprintf(sound_text, sizeof(sound_text), "none");
    else if (sound.dsp_major == 0)
        snprintf(sound_text, sizeof(sound_text), "%s, %s", sound.name, fm);
    else
        snprintf(sound_text, sizeof(sound_text), "%s, IRQ %u, DMA %u, %s", sound.name, config.sound_irq,
            config.sound_dma, fm);

    if (config.cdrom == GDOX_CDROM_NONE)
        snprintf(cdrom, sizeof(cdrom), "none");
    else
        snprintf(cdrom, sizeof(cdrom), "%s, %s", k_cdrom_speeds[config.cdrom_speed].name,
            k_cdrom_positions[config.cdrom].name);

    for (int i = 0; i < config.floppy_drives; i++)
    {
        strncat_fit(floppies, i == 0 ? "" : ", ", sizeof(floppies));
        strncat_fit(floppies, k_floppy_labels[config.floppy_type[i]], sizeof(floppies));
    }

    const char* slots = (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0 ? "ISA and PCI" :
        (profile.features & GDOX_MACHINE_FEATURE_LOCAL_BUS) != 0 ? "ISA and VL-Bus" : "ISA";
    u32 video_kb = video.memory_size / 1024;

    if (config.gus)
    {
        char gus_text[48];
        snprintf(gus_text, sizeof(gus_text), "Gravis UltraSound, IRQ %d, DMA %d", get_gus_irq(config),
            get_gus_dma(config));

        if (config.sound_card == GDOX_SOUND_CARD_NONE)
            snprintf(sound_text, sizeof(sound_text), "%s", gus_text);
        else
        {
            strncat_fit(sound_text, ", ", sizeof(sound_text));
            strncat_fit(sound_text, gus_text, sizeof(sound_text));
        }
    }

    if (config.dss)
    {
        if ((config.sound_card == GDOX_SOUND_CARD_NONE) && !config.gus)
            sound_text[0] = 0;
        else
            strncat_fit(sound_text, ", ", sizeof(sound_text));

        strncat_fit(sound_text, "Disney Sound Source", sizeof(sound_text));
    }

    const char* mpu_text = config.mpu == GDOX_MPU_INTELLIGENT ? "MPU-401" :
        config.mpu == GDOX_MPU_UART ? "MPU-401 UART" : "none";
    char network[48] = "none";

    if (config.network_card == GDOX_NETWORK_CARD_NE2000)
        snprintf(network, sizeof(network), "NE2000, %Xh, IRQ %u", config.network_base, config.network_irq);

    snprintf(text, text_size, "Model: %s, %s (%s)\nCPU: %s at %u MHz\nFPU: %s\nRAM: %u MB, %s address bus\n"
        "Bus: %u MHz, %s slots\nVideo: %s, %u %s\nSound: %s\nMIDI: %s\nMouse: %s\nNetwork: %s\nHard disks: %s\nCD-ROM: %s\n"
        "Floppy drives: %s\nDrive timing: %s", profile.name, profile.models, profile.released,
        k_machine_cpus[config.cpu].name, config.cpu_clock_rate / 1000000, fpu, config.ram_size / (1024 * 1024),
        k_machine_memory_maps[profile.map].name, profile.bus_clock_rate / 1000000, slots, video.name,
        video_kb >= 1024 ? video_kb / 1024 : video_kb, video_kb >= 1024 ? "MB" : "KB", sound_text,
        mpu_text, config.mouse == GDOX_MOUSE_NONE ? "none" : k_mice[config.mouse].name, network,
        config.ide ? "IDE" : "none", cdrom, config.floppy_drives > 0 ? floppies : "none",
        k_drive_timings[config.drive_timing < GDOX_DRIVE_TIMING_COUNT ? config.drive_timing : 0].name);
}

static void draw_machine_profile_tooltip(GDOX_Machine_Model model)
{
    const GDOX_Machine_Profile& profile = k_machine_profiles[model];
    char ram[96] = "";

    for (int i = 0; profile.ram_sizes_mb[i] != 0; i++)
    {
        char size[8];
        snprintf(size, sizeof(size), i == 0 ? "%d" : ", %d", profile.ram_sizes_mb[i]);
        strncat_fit(ram, size, sizeof(ram));
    }

    ImGui::BeginTooltip();
    ImGui::Text("Models: %s", profile.models);
    ImGui::Text("Released: %s", profile.released);
    ImGui::Text("CPU: %s at %d MHz", k_machine_cpus[profile.cpu].name, (int)(profile.cpu_clock_rate / 1000000));
    ImGui::Text("FPU: %s", get_machine_fpu_text(profile));
    ImGui::Text("RAM: %s MB", ram);
    ImGui::Text("Floppy drives: %d", profile.floppy_drives);

    if (!profile.emulated)
    {
        ImGui::Separator();
        ImGui::TextDisabled("Not emulated yet");
    }

    I386_Dynarec_Info dynarec;
    emu_get_core()->GetI386()->GetDynarecInfo(dynarec);

    if (!dynarec.available && (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0)
    {
        ImGui::Separator();
        ImGui::Text("No dynarec on this host.");
        ImGui::Text("The interpreter runs it at a fraction of its speed.");
    }

    ImGui::EndTooltip();
}

static void menu_boot_device(void)
{
    static const char* const names[GDOX_BOOT_DEVICE_COUNT] = { "", "Floppy 1", "Floppy 2", "Hard Disk", "CD-ROM" };
    GeardoxCore* core = emu_get_core();
    const GDOX_Machine_Config& config = core->GetPendingMachineConfig();

    for (int i = GDOX_BOOT_DEVICE_FLOPPY_0; i < GDOX_BOOT_DEVICE_COUNT; i++)
    {
        bool enabled = true;

        if ((i == GDOX_BOOT_DEVICE_FLOPPY_0) || (i == GDOX_BOOT_DEVICE_FLOPPY_1))
            enabled = (i - GDOX_BOOT_DEVICE_FLOPPY_0) < config.floppy_drives;
        else if (i == GDOX_BOOT_DEVICE_HARD_DISK)
            enabled = core->HasHardDisks();
        else if (i == GDOX_BOOT_DEVICE_CDROM)
            enabled = config.cdrom != GDOX_CDROM_NONE;

        if ((i == GDOX_BOOT_DEVICE_HARD_DISK) || (i == GDOX_BOOT_DEVICE_CDROM))
            ImGui::Separator();

        if (ImGui::MenuItem(names[i], NULL, false, enabled))
        {
            core->SetBootDevice((GDOX_Boot_Device)i);
            gui_action_reset();
        }
    }
}

static void get_machine_summary(const GDOX_Machine_Config& config, char* text, size_t text_size)
{
    char cpu[96];
    get_machine_cpu_text(config, cpu, sizeof(cpu));
    const char* name = strncmp(cpu, "80", 2) == 0 ? cpu + 2 : cpu;
    snprintf(text, text_size, "%s · %u MB", name, config.ram_size / (1024 * 1024));
}

static float get_combo_items_width(const char* items)
{
    float text_width = 0.0f;

    for (const char* item = items; *item != 0; item += strlen(item) + 1)
        text_width = MAX(text_width, ImGui::CalcTextSize(item).x);

    return gui_get_combo_width(text_width);
}

static void menu_video(void)
{
    if (ImGui::BeginMenu("Video"))
    {
        gui_in_use = true;

        bool is_recording = emu_is_video_recording();

        if (ImGui::MenuItem("Full Screen", config_hotkeys[config_HotkeyIndex_Fullscreen].str, &config_emulator.fullscreen, !is_recording))
        {
            application_trigger_fullscreen(config_emulator.fullscreen);
        }

#if !defined(__APPLE__)
        if (ImGui::BeginMenu("Fullscreen Mode", !is_recording))
        {
            const char* modes = "Borderless\0Exclusive\0\0";
            ImGui::PushItemWidth(get_combo_items_width(modes));
            if (ImGui::Combo("##fullscreen_mode", &config_emulator.fullscreen_mode, modes) &&
                config_emulator.fullscreen)
            {
                application_trigger_fullscreen(true);
            }
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }
#endif

        ImGui::Separator();

        ImGui::MenuItem("Always Show Menu", config_hotkeys[config_HotkeyIndex_ShowMainMenu].str, &config_emulator.always_show_menu);

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("This option will enable menu even in fullscreen.");
            ImGui::Text("Menu always shows in debug mode.");
            ImGui::EndTooltip();
        }

        if (ImGui::MenuItem("Resize Window to Content", NULL, false, !is_recording))
        {
            if (!config_debug.debug)
            {
                application_trigger_fit_to_content(gui_main_window_width, gui_main_window_height + gui_main_menu_height);
            }
        }

        ImGui::Separator();

        const GDOX_Game_Info& game = emu_game_get_info();

        if (begin_game_menu("Scale", emu_game_get_source("video", "scale")))
        {
            int scale = game.scale;
            int manual = game.scale_manual;
            ImGui::BeginDisabled(scale >= 0);
            const char* scales = "Integer Scale (Auto)\0Integer Scale (Manual)\0"
                "Scale to Window Height\0Scale to Window Width & Height\0\0";
            ImGui::PushItemWidth(get_combo_items_width(scales));
            ImGui::Combo("##scale", scale >= 0 ? &scale : &config_video.scale, scales);

            if ((scale >= 0 ? scale : config_video.scale) == 1)
                ImGui::SliderInt("##scale_manual", scale >= 0 ? &manual : &config_video.scale_manual, 1, 20);

            ImGui::PopItemWidth();
            ImGui::EndDisabled();
            ImGui::EndMenu();
        }

        if (begin_game_menu("Aspect Ratio", emu_game_get_source("video", "aspect_ratio")))
        {
            int ratio = game.aspect_ratio;
            ImGui::BeginDisabled(ratio >= 0);
            const char* ratios = "Square Pixels (1:1 PAR)\0Standard (4:3 DAR)\0Wide (16:9 DAR)\0Wide (16:10 DAR)\0\0";
            ImGui::PushItemWidth(get_combo_items_width(ratios));
            ImGui::Combo("##ratio", ratio >= 0 ? &ratio : &config_video.ratio, ratios);
            ImGui::EndDisabled();
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        bool native = game.native_resolution != 0;
        if (ImGui::MenuItem("Native Resolution", "", game.native_resolution >= 0 ? &native : &config_video.native_resolution,
            game.native_resolution < 0))
            emu_set_native_resolution(config_video.native_resolution);

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Output one pixel per game pixel, as shaders expect.");
            ImGui::Text("When disabled, zoomed modes are output at monitor resolution.");
            ImGui::EndTooltip();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Vertical Sync"))
        {
#if defined(_WIN32)
            const char* sync_modes = "Disabled\0Fixed Vertical Sync\0Variable Refresh Rate (VRR)\0\0";
#else
            const char* sync_modes = "Disabled\0Enabled\0\0";
#endif
            ImGui::PushItemWidth(get_combo_items_width(sync_modes));

            if (ImGui::Combo("##sync_mode", &config_video.sync_mode, sync_modes))
            {
                if (config_video.sync_mode != config_VideoSync_Disabled)
                {
                    config_audio.sync = true;
                    config_emulator.ffwd = false;
                    emu_audio_reset();
                }

                display_use_vsync_if_enabled();
            }

            ImGui::PopItemWidth();

#if defined(_WIN32)
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Disabled: do not synchronize presentation to the monitor.");
                ImGui::Text("Fixed Vertical Sync: use normal VSync.");
                ImGui::Text("VRR: present at the emulator frame rate.");
                ImGui::Text("\nVRR requires fullscreen, a VRR display, and G-SYNC,");
                ImGui::Text("FreeSync, or Adaptive Sync enabled in your monitor and GPU driver settings.");
                ImGui::EndTooltip();
            }
#endif
            ImGui::EndMenu();
        }

        ImGui::MenuItem("Show FPS", "", &config_video.fps);

        ImGui::Separator();

        gui_shader_menu();
        menu_video_monitor_controls();

        ImGui::Separator();

        int cga_source = emu_game_get_source("machine", "cga_output");

        if (begin_game_menu("CGA Output", cga_source))
        {
            int output = emu_game_get_cga_output() >= 0 ? emu_game_get_cga_output() : config_video.cga_output;
            int base = emu_game_get_base_cga_output();
            char game_default[64];
            get_game_default_label(k_cga_outputs[base >= 0 ? base : config_video.cga_output].name, game_default,
                sizeof(game_default));
            float text_width = ImGui::CalcTextSize(game_default).x;

            for (int i = 0; i < GDOX_CGA_OUTPUT_COUNT; i++)
                text_width = MAX(text_width, ImGui::CalcTextSize(k_cga_outputs[i].name).x);

            ImGui::PushItemWidth(gui_get_combo_width(text_width));

            if (begin_game_combo("##cga_output", k_cga_outputs[output].name, cga_source))
            {
                if (game_default_item(game_default, cga_source))
                {
                    emu_game_set_cga_output(base);
                    emu_update_cga_output();
                }

                for (int i = 0; i < GDOX_CGA_OUTPUT_COUNT; i++)
                {
                    if (ImGui::Selectable(k_cga_outputs[i].name, output == i))
                    {
                        if (emu_game_is_open())
                            emu_game_set_cga_output(i);
                        else
                            config_video.cga_output = i;

                        emu_update_cga_output();
                    }
                }

                ImGui::EndCombo();
            }
            else if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("The monitor on the IBM CGA's output.");
                ImGui::Text("Auto: composite colour in 640x200 with colour burst.");
                ImGui::Text("Other modes use RGB.");
                gui_draw_game_source_tooltip(cga_source);
                ImGui::EndTooltip();
            }

            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        menu_video_glide();
        ImGui::Separator();

        if (ImGui::BeginMenu("Theme"))
        {
            const char* themes = "Light\0Dark\0\0";
            ImGui::PushItemWidth(get_combo_items_width(themes));

            if (ImGui::Combo("##theme", &config_emulator.theme, themes))
            {
                gui_set_style();
            }

            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Background Color"))
        {
            draw_background_color_menu("Dark Theme", config_Theme_Dark);
            draw_background_color_menu("Light Theme", config_Theme_Light);

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
}

static void menu_video_monitor_controls(void)
{
    if (!ImGui::BeginMenu("Monitor Controls"))
        return;

    config_Monitor& monitor = config_video.monitor;
    ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
    float gamma = (float)monitor.gamma / 100.0f;

    ImGui::PushItemWidth(250.0f);
    ImGui::SliderInt("##monitor_brightness", &monitor.brightness, -100, 100, "Brightness = %d", flags);
    ImGui::SliderInt("##monitor_contrast", &monitor.contrast, 50, 200, "Contrast = %d%%", flags);
    ImGui::SliderInt("##monitor_saturation", &monitor.saturation, 0, 200, "Saturation = %d%%", flags);
    ImGui::SliderInt("##monitor_hue", &monitor.hue, -60, 60, "Hue = %d", flags);

    if (ImGui::SliderInt("##monitor_temperature", &monitor.temperature, 4000, 12000, "Temperature = %d K", flags))
        monitor.temperature = ((monitor.temperature + 50) / 100) * 100;

    if (ImGui::SliderFloat("##monitor_gamma", &gamma, 0.5f, 2.0f, "Gamma = %.2f", flags))
        monitor.gamma = (int)((gamma * 100.0f) + 0.5f);

    ImGui::PopItemWidth();
    ImGui::Separator();

    if (ImGui::MenuItem("Restore Defaults"))
        monitor = config_monitor_defaults;

    ImGui::EndMenu();
}

static void draw_background_color_menu(const char* label, int theme)
{
    if (ImGui::BeginMenu(label))
    {
        ImGui::PushID(theme);

        ImGui::ColorEdit3("##normal_bg", config_video.background_color[theme], ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float);
        ImGui::SameLine();
        ImGui::Text("Normal Background");

        ImGui::Separator();

        if (ImGui::ColorEdit3("##debugger_bg", config_video.background_color_debugger[theme], ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float))
        {
            if (config_emulator.theme == theme)
                gui_set_style();
        }

        ImGui::SameLine();
        ImGui::Text("Debugger Background");

        ImGui::PopID();
        ImGui::EndMenu();
    }
}

static void menu_input(void)
{
    if (ImGui::BeginMenu("Input"))
    {
        gui_in_use = true;

        if (ImGui::MenuItem("Capture Mouse", config_hotkeys[config_HotkeyIndex_MouseCapture].str, false,
            !emu_is_empty() && emu_has_pointer()))
            game_focus_set_mouse(true);

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Locks the mouse in the window. Hotkeys keep working.");
            ImGui::Text("Going fullscreen also captures it.");
            ImGui::EndTooltip();
        }

        if (ImGui::MenuItem("Game Focus", config_hotkeys[config_HotkeyIndex_GameFocus].str, false, !emu_is_empty()))
            game_focus_set(true);

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Locks the mouse in the window and turns hotkeys off,");
            ImGui::Text("except Game Focus, Fullscreen, Keyboard Mapper,");
            ImGui::Text("Virtual Keyboard and Gamepad Layout.");
            ImGui::EndTooltip();
        }

        if (ImGui::BeginMenu("Virtual Keyboard"))
        {
            if (ImGui::MenuItem("Show Keyboard", config_hotkeys[config_HotkeyIndex_VirtualKeyboard].str,
                emu_virtual_keyboard_is_open(), !emu_is_empty() && !emu_key_mapper_is_open()))
                emu_virtual_keyboard_toggle();

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Press PC keys while the game runs.");
                ImGui::Text("Right-click a key or use Hold to keep it pressed.");
                ImGui::EndTooltip();
            }

            if (ImGui::BeginMenu("Position"))
            {
                const char* values = "Bottom\0Top\0";
                ImGui::PushItemWidth(get_combo_items_width(values));
                if (ImGui::Combo("##virtual_keyboard_position", &config_input.virtual_keyboard_position, values))
                    emu_get_core()->GetVirtualKeyboard()->SetTop(config_input.virtual_keyboard_position == 1);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Opacity"))
            {
                const char* values = "50%\0" "65%\0" "85%\0" "100%\0";
                ImGui::PushItemWidth(get_combo_items_width(values));
                ImGui::Combo("##virtual_keyboard_opacity", &config_input.virtual_keyboard_opacity, values);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Keyboard"))
        {
            if (ImGui::MenuItem("Keyboard Mapper...", config_hotkeys[config_HotkeyIndex_KeyboardMapper].str,
                emu_key_mapper_is_open(), !emu_is_empty()))
                emu_key_mapper_toggle();

            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::BeginTooltip();
                ImGui::Text("Binds host keys to PC keys, for this game only.");
                ImGui::Text("The PC pauses while it's open.");
                ImGui::EndTooltip();
            }

            bool key_mapping = emu_key_mapping_is_enabled();

            if (ImGui::MenuItem("Key Mapping", config_hotkeys[config_HotkeyIndex_KeyMapping].str, &key_mapping,
                !emu_is_empty()))
                gui_action_toggle_key_mapping();

            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::BeginTooltip();
                ImGui::Text("Off: every key types its own, to name a");
                ImGui::Text("character in a game that moves on letters.");
                ImGui::EndTooltip();
            }

            ImGui::Separator();

            if (input_macro_get_owner() == Input_Macro_Owner_GUI)
            {
                if (ImGui::MenuItem("Stop Pasting"))
                    gui_action_stop_pasting();
            }
            else
            {
                if (ImGui::MenuItem("Paste as Keystrokes", config_hotkeys[config_HotkeyIndex_PasteKeystrokes].str,
                    false, !emu_is_empty() && input_macro_get_owner() == Input_Macro_Owner_None))
                    gui_action_paste_keystrokes();

                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Types the clipboard on the PC keyboard,");
                    ImGui::Text("up to %d characters.", k_input_macro_max_paste);
                    ImGui::Text("Characters it can't type are skipped.");
                    ImGui::EndTooltip();
                }
            }

            ImGui::EndMenu();
        }

        if (begin_game_menu("Mouse", emu_game_get_source("input", "mouse_sensitivity")))
        {
            int sensitivity = emu_game_get_info().mouse_sensitivity;
            ImGui::BeginDisabled(sensitivity >= 0);
            ImGui::SliderInt("##mouse_sensitivity", sensitivity >= 0 ? &sensitivity : &config_emulator.mouse_sensitivity,
                1, 15, "Sensitivity = %d");
            ImGui::EndDisabled();

            ImGui::EndMenu();
        }

        ImGui::Separator();

        int joystick_source = emu_game_get_source("input", "joystick");

        if (begin_game_menu("Emulated Joystick", joystick_source))
        {
            int joystick = emu_game_get_joystick() >= 0 ? emu_game_get_joystick() : config_input.joystick_type;
            int base = emu_game_get_base_joystick();
            char game_default[64];
            get_game_default_label(k_joysticks[base >= 0 ? base : config_input.joystick_type].name, game_default,
                sizeof(game_default));
            float text_width = ImGui::CalcTextSize(game_default).x;

            for (int i = 0; i < GDOX_JOYSTICK_TYPE_COUNT; i++)
                text_width = MAX(text_width, ImGui::CalcTextSize(k_joysticks[i].name).x);

            ImGui::PushItemWidth(gui_get_combo_width(text_width));

            if (begin_game_combo("##joystick", k_joysticks[joystick].name, joystick_source))
            {
                if (game_default_item(game_default, joystick_source))
                {
                    emu_game_set_joystick(base);
                    emu_update_joystick_type();
                }

                for (int i = 0; i < GDOX_JOYSTICK_TYPE_COUNT; i++)
                {
                    if (ImGui::Selectable(k_joysticks[i].name, joystick == i))
                    {
                        if (emu_game_is_open())
                            emu_game_set_joystick(i);
                        else
                            config_input.joystick_type = i;

                        emu_update_joystick_type();
                    }
                }

                ImGui::EndCombo();
            }
            else if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("What Host Gamepad 1 plays on the game port as Joystick.");
                ImGui::Text("Joystick: analog stick, two buttons.");
                ImGui::Text("Gravis GamePad: 8-way D-pad or left stick, four buttons.");
                ImGui::Text("CH FlightStick Pro: stick and four buttons.");
                ImGui::Text("Its throttle is the right stick, its hat the D-pad.");
                gui_draw_game_source_tooltip(joystick_source);
                ImGui::EndTooltip();
            }

            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        ImGui::Separator();

        menu_input_gamepad(0);
        menu_input_gamepad(1);

        ImGui::Separator();

        if (ImGui::MenuItem("Gamepad Layout...", config_hotkeys[config_HotkeyIndex_GamepadLayout].str))
            gui_toggle_gamepad_layout();

        if (ImGui::MenuItem("Automatic Gamepad Mapping", NULL, &config_input.automatic_gamepad_mapping))
            gamepad_release_keys();

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Use recommended keyboard and mouse controls from the game database.");
            ImGui::Text("Your per-game changes and gamepad shortcuts take priority.");
            ImGui::Text("Off keeps mappings from your own descriptors.");
            ImGui::EndTooltip();
        }

        ImGui::EndMenu();
    }
}

static void menu_audio(void)
{
    if (ImGui::BeginMenu("Audio"))
    {
        gui_in_use = true;

        bool mute = !config_audio.enable;

        if (ImGui::MenuItem("Mute All Audio", config_hotkeys[config_HotkeyIndex_Mute].str, &mute))
        {
            config_audio.enable = !mute;
            emu_audio_mute(mute);
        }

        ImGui::Separator();

        menu_audio_level(GDOX_AUDIO_LEVEL_MASTER);
        ImGui::Separator();

        for (int i = GDOX_AUDIO_LEVEL_FM; i < GDOX_AUDIO_LEVEL_COUNT; i++)
            menu_audio_level(i);

        ImGui::Separator();
        menu_audio_midi();
        menu_audio_synths();
        menu_audio_ultrasnd();
        menu_audio_awe32();
        ImGui::Separator();

        if (ImGui::BeginMenu("Buffer Size", config_audio.enable))
        {
            ImGui::PushItemWidth(150.0f);

            if (ImGui::SliderInt("##buffer_count", &config_audio.buffer_count, 2, 5, "Buffers = %d"))
            {
                emu_audio_restart();
            }

            ImGui::PopItemWidth();

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Audio latency: %.0f ms", sound_queue_get_target_latency_ms());
                ImGui::Text("\nLower values reduce audio latency.");
                ImGui::Text("Higher values prevent audio underruns.");
                ImGui::Text("Enabling VSync may force higher buffer counts.");

                ImGui::EndTooltip();
            }

            ImGui::EndMenu();
        }

#ifndef GDOX_DISABLE_VGMRECORDER
        ImGui::Separator();

        if (ImGui::BeginMenu("VGM Recorder"))
        {
            bool is_recording = emu_is_vgm_recording();

            if (ImGui::MenuItem("Start Recording...", "", false, !is_recording && !emu_is_empty()))
            {
                save_vgm = true;
            }

            if (ImGui::MenuItem("Stop Recording", "", false, is_recording))
            {
                emu_stop_vgm_recording();
                gui_notify(gui_NotificationInfo, ICON_MD_STOP, "VGM recording stopped", NULL, "vgm");
            }

            ImGui::EndMenu();
        }
#endif

        ImGui::EndMenu();
    }
}

static void menu_audio_level(int level)
{
    const GDOX_Audio_Level_Info& info = k_audio_levels[level];
    int engine = (level == GDOX_AUDIO_LEVEL_MT32) ? GDOX_MIDI_ENGINE_MT32 :
        (level == GDOX_AUDIO_LEVEL_GM) ? GDOX_MIDI_ENGINE_SOUNDFONT : GDOX_MIDI_ENGINE_NONE;
    bool enabled = config_audio.enable && ((engine == GDOX_MIDI_ENGINE_NONE) || emu_synth_is_compiled(engine));
    int volume_source = emu_game_get_source("sound", info.volume_key);
    int mute_source = IsValidPointer(info.mute_key) ? emu_game_get_source("sound", info.mute_key) :
        (int)Emu_Game_Source_User;

    if (!begin_game_menu(info.name, MAX(volume_source, mute_source), enabled))
        return;

    ImGui::PushID(level);
    menu_audio_level_default(level, volume_source, mute_source);
    menu_audio_level_mute(level, mute_source);
    menu_audio_level_volume(level, volume_source);
    ImGui::PopID();
    ImGui::EndMenu();
}

static void menu_audio_level_default(int level, int volume_source, int mute_source)
{
    int base_volume = emu_game_get_base_volume(level);
    int base_mute = emu_game_get_base_mute(level);
    int volume = base_volume >= 0 ? base_volume : get_volume_percent(config_audio.volumes[level]);
    bool muted = base_mute >= 0 ? (base_mute == 1) : config_audio.mutes[level];
    bool changed = (volume_source == Emu_Game_Source_Change) || (mute_source == Emu_Game_Source_Change);
    char value[32];
    char label[64];
    snprintf(value, sizeof(value), "%d%%%s", volume, muted ? ", muted" : "");
    get_game_default_label(value, label, sizeof(label));

    if (game_default_item(label, changed ? Emu_Game_Source_Change : Emu_Game_Source_User))
    {
        emu_game_set_level(level, base_volume, base_mute, true);
        emu_audio_update_levels();
    }
}

static void menu_audio_level_mute(int level, int source)
{
    if (!IsValidPointer(k_audio_levels[level].mute_key))
        return;

    bool synth = (level == GDOX_AUDIO_LEVEL_MT32) || (level == GDOX_AUDIO_LEVEL_GM);
    bool mute = emu_audio_get_mute(level);
    bool pushed = gui_push_game_source_color(source);
    bool clicked = ImGui::MenuItem("Mute", "", &mute);

    if (pushed)
        ImGui::PopStyleColor();

    if (clicked)
    {
        if (emu_game_is_open())
            emu_game_set_level(level, emu_game_get_volume(level), mute ? 1 : 0, true);
        else
            config_audio.mutes[level] = mute;

        emu_audio_update_levels();
    }

    if (ImGui::IsItemHovered() && (synth || (source != Emu_Game_Source_User)))
    {
        ImGui::BeginTooltip();

        if (synth)
            ImGui::Text("The game's instruments stay loaded.");

        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::Separator();
}

static void menu_audio_level_volume(int level, int source)
{
    int volume = get_volume_percent(emu_audio_get_volume(level));
    bool pushed = gui_push_game_source_color(source);
    ImGui::PushItemWidth(200.0f);

    if (ImGui::SliderInt("##volume", &volume, 0, 200, "Volume = %d%%", ImGuiSliderFlags_AlwaysClamp))
    {
        if (emu_game_is_open())
            emu_game_set_level(level, volume, emu_game_get_mute(level), false);
        else
            config_audio.volumes[level] = (float)volume / 100.0f;

        emu_audio_update_levels();
    }

    if (ImGui::IsItemDeactivatedAfterEdit() && emu_game_is_open())
        emu_game_set_level(level, emu_game_get_volume(level), emu_game_get_mute(level), true);

    ImGui::PopItemWidth();

    if (pushed)
        ImGui::PopStyleColor();

    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();

        if (level == GDOX_AUDIO_LEVEL_MT32)
            ImGui::Text("Geardox's own MT-32.\nAn external port keeps its own volume.");
        else if (level == GDOX_AUDIO_LEVEL_GM)
            ImGui::Text("Geardox's own General MIDI synth.\nAn external port keeps its own volume.");

        ImGui::Text("Anything above 100%% may cause clipping.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }
}

static int get_volume_percent(float volume)
{
    return (int)((volume * 100.0f) + 0.5f);
}

static void menu_audio_midi(void)
{
    bool builtin = emu_synth_is_compiled(GDOX_MIDI_ENGINE_MT32) || emu_synth_is_compiled(GDOX_MIDI_ENGINE_SOUNDFONT);

    if (!ImGui::BeginMenu("MIDI Out", MidiPort::IsSupported() || builtin))
        return;

    emu_midi_prepare();

    menu_audio_midi_out("General MIDI", GDOX_MIDI_SYNTH_GM, &config_audio.midi_gm_out, &config_audio.midi_gm_port);
    menu_audio_midi_out("MT-32", GDOX_MIDI_SYNTH_MT32, &config_audio.midi_mt32_out, &config_audio.midi_mt32_port);
    ImGui::Separator();
    menu_audio_midi_game_music();
    ImGui::Separator();

    MidiSynth* synth = emu_get_core()->GetAudio()->GetMidiSynth();
    const char* port = emu_midi_get_port();
    const char* wanted = emu_midi_get_wanted_port();

    if (synth->IsActive())
        ImGui::TextColored(midi_playing_color, "Playing on %s", emu_synth_get_label(synth->GetEngine()));
    else if (port[0] != 0)
        ImGui::TextColored(midi_playing_color, "Playing on %s", port);
    else if (wanted[0] != 0)
        ImGui::TextColored(midi_stopped_color, "%s not found", wanted);
    else
        ImGui::TextColored(midi_stopped_color, "No MIDI output");

    ImGui::EndMenu();
}

static void menu_audio_midi_out(const char* label, int synth, int* out, std::string* port)
{
    if (!ImGui::BeginMenu(label))
        return;

    int engine = emu_synth_get_engine(synth);
    bool mt32 = synth == GDOX_MIDI_SYNTH_MT32;
    bool shown[GDOX_MIDI_OUT_COUNT] = { emu_synth_is_compiled(engine), MidiPort::IsSupported(), true };
    const char* labels[GDOX_MIDI_OUT_COUNT] = { get_builtin_label(engine), k_midi_outs[GDOX_MIDI_OUT_EXTERNAL].name,
        k_midi_outs[GDOX_MIDI_OUT_NONE].name };
    int current = CLAMP(*out, 0, GDOX_MIDI_OUT_COUNT - 1);
    float text_width = 0.0f;

    if (!shown[current])
        current = GDOX_MIDI_OUT_NONE;

    for (int i = 0; i < GDOX_MIDI_OUT_COUNT; i++)
    {
        if (shown[i])
            text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);
    }

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (ImGui::BeginCombo(mt32 ? "##midi_mt32_out" : "##midi_gm_out", labels[current]))
    {
        for (int i = 0; i < GDOX_MIDI_OUT_COUNT; i++)
        {
            if (shown[i] && ImGui::Selectable(labels[i], current == i))
            {
                *out = i;
                emu_midi_update_port();
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Where %s music plays.", mt32 ? "MT-32" : "General MIDI");
        ImGui::Text("External Port: a synth outside Geardox.");
        ImGui::Text("None or no %s: the %s output plays it.", mt32 ? "ROMs" : "sound bank",
            mt32 ? "General MIDI" : "MT-32");
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();

    if (current == GDOX_MIDI_OUT_EXTERNAL)
        menu_audio_midi_port(mt32 ? "##midi_mt32_port" : "##midi_gm_port", port);

    ImGui::EndMenu();
}

// The list is read again each time the submenu opens, so a synth started after Geardox shows up
static void menu_audio_midi_port(const char* id, std::string* port)
{
    if (!ImGui::BeginMenu("Port"))
        return;

    update_midi_ports();

    char missing[MIDI_PORT_NAME_SIZE + 16];
    const char* preview = k_midi_outs[GDOX_MIDI_OUT_NONE].name;
    float text_width = ImGui::CalcTextSize(preview).x;
    int selected = find_midi_port(port->c_str());

    for (int i = 0; i < (int)midi_ports.size(); i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(midi_ports[i].id).x);

    if (selected >= 0)
        preview = midi_ports[selected].id;
    else if (!port->empty())
    {
        snprintf(missing, sizeof(missing), "%s (not found)", port->c_str());
        preview = missing;
        text_width = MAX(text_width, ImGui::CalcTextSize(missing).x);
    }

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (ImGui::BeginCombo(id, preview))
    {
        if (ImGui::Selectable(k_midi_outs[GDOX_MIDI_OUT_NONE].name, port->empty()))
        {
            port->clear();
            emu_midi_update_port();
        }

        for (int i = 0; i < (int)midi_ports.size(); i++)
        {
            ImGui::PushID(i);

            if (ImGui::Selectable(midi_ports[i].id, i == selected))
            {
                *port = midi_ports[i].id;
                emu_midi_update_port();
            }

            ImGui::PopID();
        }

        if (!port->empty() && (selected < 0))
            ImGui::Selectable(missing, true, ImGuiSelectableFlags_Disabled);

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("A synth outside Geardox.");
        ImGui::Text("Start it before opening this menu.");
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
}

static void menu_audio_midi_game_music(void)
{
    int source = MAX(emu_game_get_source("sound", "midi"), MAX(emu_game_get_source("sound", "midi_out"),
        emu_game_get_source("sound", "midi_port")));
    bool game = emu_game_is_open();

    if (!begin_game_menu("Game Music", source))
        return;

    const char* labels[GDOX_MIDI_SYNTH_COUNT + 1] = { "Auto", k_midi_synths[GDOX_MIDI_SYNTH_GM].name,
        k_midi_synths[GDOX_MIDI_SYNTH_MT32].name };
    int forced = emu_midi_get_forced_synth();
    int base = emu_game_get_base_midi();
    std::string game_port = emu_game_get_midi_port();
    std::string base_port = emu_game_get_base_midi_port();
    bool external = game && !game_port.empty() && (emu_game_get_midi_out() != GDOX_MIDI_OUT_BUILTIN);
    bool ports = game && MidiPort::IsSupported();
    int selected = -1;
    char game_default[64];
    char detected[64];
    char missing[MIDI_PORT_NAME_SIZE + 16];
    const char* preview = labels[forced + 1];

    if (base < 0)
        base = config_audio.midi_default > 0 ? CLAMP(config_audio.midi_default - 1, 0, GDOX_MIDI_SYNTH_COUNT - 1) : -1;

    get_game_default_label(labels[base + 1], game_default, sizeof(game_default));

    if ((forced < 0) && emu_midi_is_detected())
    {
        snprintf(detected, sizeof(detected), "Auto: %s", k_midi_synths[emu_midi_get_synth()].name);
        preview = detected;
    }

    if (ports)
    {
        update_midi_ports();
        selected = find_midi_port(game_port.c_str());
    }

    if (external && (selected >= 0))
        preview = midi_ports[selected].id;
    else if (external)
    {
        snprintf(missing, sizeof(missing), "%s (not found)", game_port.c_str());
        preview = missing;
    }

    float text_width = MAX(ImGui::CalcTextSize(game_default).x, ImGui::CalcTextSize(preview).x);

    for (int i = 0; i <= GDOX_MIDI_SYNTH_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(labels[i]).x);

    for (int i = 0; ports && (i < (int)midi_ports.size()); i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(midi_ports[i].id).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##midi_game_music", preview, source))
    {
        if (game_default_item(game_default, source))
        {
            emu_game_set_midi(emu_game_get_base_midi());
            emu_game_set_midi_out(emu_game_get_base_midi_out(), base_port.c_str());
            emu_midi_update_port();
        }

        for (int i = game ? 1 : 0; i <= GDOX_MIDI_SYNTH_COUNT; i++)
        {
            bool current = game ? (!external && (forced == i - 1) && (source == Emu_Game_Source_Change)) :
                (config_audio.midi_default == i);

            if (!ImGui::Selectable(labels[i], current))
                continue;

            if (game)
            {
                emu_game_set_midi(i - 1);
                emu_game_set_midi_out(emu_game_get_base_midi_out(), base_port.c_str());
            }
            else
                config_audio.midi_default = i;

            emu_midi_update_port();
        }

        if (ports && !midi_ports.empty())
            ImGui::Separator();

        for (int i = 0; ports && (i < (int)midi_ports.size()); i++)
        {
            ImGui::PushID(i);

            if (ImGui::Selectable(midi_ports[i].id, external && (i == selected)))
            {
                emu_game_set_midi_out(GDOX_MIDI_OUT_EXTERNAL, midi_ports[i].id);
                emu_midi_update_port();
            }

            ImGui::PopID();
        }

        if (external && (selected < 0))
            ImGui::Selectable(missing, true, ImGuiSelectableFlags_Disabled);

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("The game's music: General MIDI or MT-32.");
        ImGui::Text("Auto: detected from what the game sends.");
        ImGui::Text("It plays on the matching output above.");

        if (ports)
            ImGui::Text("A port: this game's music goes there.");
        else if (!game)
            ImGui::Text("No game open: the default for all games.");

        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
}

static void menu_audio_synths(void)
{
    bool mt32 = emu_synth_is_compiled(GDOX_MIDI_ENGINE_MT32);
    bool gm = emu_synth_is_compiled(GDOX_MIDI_ENGINE_SOUNDFONT);

    if (!ImGui::BeginMenu("Built-in Synths", mt32 || gm))
        return;

    menu_audio_synth_mt32();
    menu_audio_synth_gm();
    ImGui::EndMenu();
}

static void menu_audio_synth_mt32(void)
{
    if (!ImGui::BeginMenu("MT-32", emu_synth_is_compiled(GDOX_MIDI_ENGINE_MT32)))
        return;

    if (ImGui::BeginMenu("ROMs"))
    {
        const char* locations = "Default Location\0Custom Location\0\0";
        ImGui::PushItemWidth(get_combo_items_width(locations));

        if (ImGui::Combo("##mt32_option", &config_audio.mt32_rom_dir_option, locations))
        {
            emu_synth_scan_mt32();
            emu_midi_update_port();
        }

        draw_synth_location_tooltip(GDOX_MIDI_ENGINE_MT32, config_audio.mt32_rom_dir_option,
            config_audio.mt32_rom_path.c_str(), "MT-32 or CM-32L control and PCM ROMs.\n"
            "Found by content, any file names.");
        ImGui::PopItemWidth();

        if (config_audio.mt32_rom_dir_option == 1)
        {
            if (ImGui::MenuItem("Choose..."))
                choose_mt32_path = true;

            ImGui::PushItemWidth(450);

            if (ImGui::InputText("##mt32_path", gui_mt32_path, IM_ARRAYSIZE(gui_mt32_path),
                ImGuiInputTextFlags_AutoSelectAll))
            {
                config_audio.mt32_rom_path.assign(gui_mt32_path);
            }

            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                emu_synth_scan_mt32();
                emu_midi_update_port();
            }

            ImGui::PopItemWidth();
        }

        ImGui::EndMenu();
    }

    menu_audio_synth_mt32_model();
    ImGui::Separator();
    bool found = emu_synth_is_available(GDOX_MIDI_ENGINE_MT32);
    ImGui::TextColored(found ? midi_playing_color : midi_stopped_color, "%s", emu_synth_get_mt32_status());

    if (found && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", emu_synth_get_mt32_folder());

    ImGui::EndMenu();
}

static void menu_audio_synth_mt32_model(void)
{
    int source = emu_game_get_source("sound", "mt32_model");

    if (!begin_game_menu("Model", source))
        return;

    int user = CLAMP(config_audio.mt32_model, 0, GDOX_MT32_MODEL_COUNT - 1);
    int model = emu_game_get_mt32_model() >= 0 ? emu_game_get_mt32_model() : user;
    int base = emu_game_get_base_mt32_model();
    char game_default[64];
    get_game_default_label(k_mt32_models[base >= 0 ? base : user].name, game_default, sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < GDOX_MT32_MODEL_COUNT; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(k_mt32_models[i].name).x);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo("##mt32_model", k_mt32_models[model].name, source))
    {
        if (game_default_item(game_default, source))
        {
            emu_game_set_mt32_model(base);
            emu_synth_update();
        }

        for (int i = 0; i < GDOX_MT32_MODEL_COUNT; i++)
        {
            if (ImGui::Selectable(k_mt32_models[i].name, model == i))
            {
                if (emu_game_is_open())
                    emu_game_set_mt32_model(i);
                else
                    config_audio.mt32_model = i;

                emu_synth_update();
            }
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::Text("Auto: CM-32L if found, otherwise MT-32.");
        ImGui::Text("Old: MT-32 ROMs 1.0x. New: 2.0x.");
        ImGui::Text("A model without its ROMs plays as Auto.");
        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
    ImGui::EndMenu();
}

static void menu_audio_synth_gm(void)
{
    if (!ImGui::BeginMenu("General MIDI", emu_synth_is_compiled(GDOX_MIDI_ENGINE_SOUNDFONT)))
        return;

    if (ImGui::BeginMenu("Sound Bank"))
    {
        const char* locations = "Default Location\0Custom Location\0\0";
        ImGui::PushItemWidth(get_combo_items_width(locations));

        if (ImGui::Combo("##soundfont_option", &config_audio.soundfont_option, locations))
        {
            emu_synth_find_soundfont();
            emu_midi_update_port();
        }

        draw_synth_location_tooltip(GDOX_MIDI_ENGINE_SOUNDFONT, config_audio.soundfont_option,
            config_audio.soundfont.c_str(), "A .sf2 or .sf3 General MIDI sound bank.\n"
            "From a folder, the first by name.");
        ImGui::PopItemWidth();

        if (config_audio.soundfont_option == 1)
        {
            if (ImGui::MenuItem("Choose..."))
                choose_soundfont = true;

            ImGui::PushItemWidth(450);

            if (ImGui::InputText("##soundfont_path", gui_soundfont_path, IM_ARRAYSIZE(gui_soundfont_path),
                ImGuiInputTextFlags_AutoSelectAll))
            {
                config_audio.soundfont.assign(gui_soundfont_path);
            }

            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                emu_synth_find_soundfont();
                emu_midi_update_port();
            }

            ImGui::PopItemWidth();
        }

        ImGui::EndMenu();
    }

    ImGui::Separator();
    bool found = emu_synth_is_available(GDOX_MIDI_ENGINE_SOUNDFONT);
    ImGui::TextColored(found ? midi_playing_color : midi_stopped_color, "%s", emu_synth_get_soundfont_status());

    if (found && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", emu_synth_get_soundfont());

    ImGui::EndMenu();
}

static void menu_audio_ultrasnd(void)
{
    if (!ImGui::BeginMenu("Gravis UltraSound"))
        return;

    const char* name = emu_dos_get_ultrasnd_name();
    bool imported = name[0] != 0;

    if (ImGui::MenuItem("Import Software..."))
        gui_file_dialog_import_ultrasnd();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("Your Gravis UltraSound 4.11 install disks.");
        ImGui::Text("A ZIP of them, or any file of the disks.");
        ImGui::Text("An installed ULTRASND folder works too: any file in it.");
        ImGui::Text("Games with the card on get its patches in C:\\ULTRASND.");
        ImGui::EndTooltip();
    }

    if (ImGui::MenuItem("Remove Software", NULL, false, imported))
        gui_dos_remove_ultrasnd();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("Deletes the imported copy.");
        ImGui::Text("Your disks aren't touched.");
        ImGui::EndTooltip();
    }

    ImGui::Separator();

    if (imported)
    {
        ImGui::TextColored(ultrasnd_imported_color, "%s, %d patches", name, emu_dos_get_ultrasnd_patches());

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", emu_dos_get_ultrasnd_path().c_str());
    }
    else
        ImGui::TextColored(ultrasnd_missing_color, "No software imported");

    ImGui::EndMenu();
}

static void menu_audio_awe32(void)
{
    static Emu_AWE32_ROM rom = Emu_AWE32_ROM_None;

    if (!ImGui::BeginMenu("AWE32"))
        return;

    if (ImGui::IsWindowAppearing())
        rom = emu_synth_check_awe32_rom();

    if (ImGui::MenuItem("Import ROM..."))
        gui_file_dialog_import_awe32();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("The 1 MB instrument ROM of your AWE32.");
        ImGui::Text("The file can have any name.");
        ImGui::Text("The card uses it after the next reset.");
        ImGui::EndTooltip();
    }

    if (ImGui::MenuItem("Remove ROM", NULL, false, rom != Emu_AWE32_ROM_None))
        gui_dos_remove_awe32();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Deletes %s", emu_synth_get_awe32_rom_path());

    ImGui::Separator();

    if (rom == Emu_AWE32_ROM_None)
        ImGui::TextColored(ultrasnd_missing_color, "No ROM imported");
    else
    {
        bool valid = rom == Emu_AWE32_ROM_Installed;
        ImGui::TextColored(valid ? ultrasnd_imported_color : ultrasnd_missing_color, valid ? "ROM imported" : "Invalid ROM");

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", emu_synth_get_awe32_rom_path());
    }

    ImGui::EndMenu();
}

static void menu_video_glide(void)
{
    if (!ImGui::BeginMenu("3dfx Voodoo Driver"))
        return;

    if (ImGui::MenuItem("Import Driver..."))
        gui_file_dialog_import_glide();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::BeginTooltip();
        ImGui::Text("A 3dfx Voodoo Graphics or Voodoo2 DOS driver:");
        ImGui::Text("its package, or the GLIDE2X.OVL file in it.");
        ImGui::Text("Each card has its own. Games with the card on");
        ImGui::Text("get it in C:\\.");
        ImGui::EndTooltip();
    }

    for (int i = GDOX_VOODOO_1; i < GDOX_VOODOO_MODEL_COUNT; i++)
    {
        const char* name = emu_dos_get_glide_name(i);
        bool imported = name[0] != 0;
        ImGui::PushID(i);
        ImGui::Separator();
        ImGui::Text("%s", k_voodoo_cards[i]);

        if (imported)
        {
            ImGui::TextColored(ultrasnd_imported_color, "%s", name);

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", emu_dos_get_glide_path(i).c_str());
        }
        else
            ImGui::TextColored(ultrasnd_missing_color, "No driver imported");

        if (ImGui::MenuItem("Remove Driver", NULL, false, imported))
            gui_dos_remove_glide(i);

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Deletes the imported copy.");
            ImGui::Text("Your files aren't touched.");
            ImGui::EndTooltip();
        }

        ImGui::PopID();
    }

    ImGui::EndMenu();
}

static void draw_synth_location_tooltip(int engine, int option, const char* custom, const char* about)
{
    if (!ImGui::IsItemHovered())
        return;

    ImGui::BeginTooltip();
    ImGui::Text("%s", about);

    if (option == 1)
        ImGui::Text("%s", custom);
    else
    {
        std::vector<std::string> folders;
        emu_synth_get_default_folders(engine, folders);

        for (size_t i = 0; i < folders.size(); i++)
            ImGui::Text("%s", folders[i].c_str());
    }

    ImGui::EndTooltip();
}

static const char* get_builtin_label(int engine)
{
    static char labels[GDOX_MIDI_ENGINE_COUNT][64];
    const char* label = emu_synth_get_label(engine);

    if (!emu_synth_is_compiled(engine) || emu_synth_is_available(engine))
        return label;

    snprintf(labels[engine], sizeof(labels[engine]), "%s (%s)", label,
        engine == GDOX_MIDI_ENGINE_MT32 ? "no ROMs" : "no sound bank");
    return labels[engine];
}

static int find_midi_port(const char* port)
{
    for (int i = 0; (port[0] != 0) && (i < (int)midi_ports.size()); i++)
    {
        if (MidiPort::IsSamePort(port, midi_ports[i].id))
            return i;
    }

    return -1;
}

static void update_midi_ports(void)
{
    if (ImGui::IsWindowAppearing())
        midi_ports_pending = true;

    if (midi_ports_pending && emu_midi_prepare())
    {
        MidiPort::ListPorts(midi_ports);
        midi_ports_pending = false;
    }
}

static void menu_debug(void)
{
#if !defined(GDOX_DISABLE_DISASSEMBLER)
    if (ImGui::BeginMenu("Debug"))
    {
        gui_in_use = true;

        if (ImGui::MenuItem("Enable", "", &config_debug.debug))
        {
            if (!config_debug.debug)
                emu_debug_cancel_step();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Save Debug Settings...", "", false, config_debug.debug))
        {
            gui_file_dialog_save_debug_settings();
        }

        if (ImGui::MenuItem("Load Debug Settings...", "", false, config_debug.debug))
        {
            gui_file_dialog_load_debug_settings();
        }

        ImGui::MenuItem("Auto Save/Load Debug Settings", "", &config_debug.auto_debug_settings, config_debug.debug);

        ImGui::Separator();

        if (ImGui::BeginMenu("MCP Server"))
        {
            bool mcp_running = emu_mcp_is_running();
            int transport_mode = emu_mcp_get_transport_mode();
            bool http_running = mcp_running && (transport_mode == 1);
            bool stdio_running = mcp_running && (transport_mode == 0);

            if (ImGui::MenuItem("Start HTTP Server", "", false, !mcp_running))
            {
                if (strlen(gui_mcp_http_address) == 0)
                    strncpy_fit(gui_mcp_http_address, "127.0.0.1", sizeof(gui_mcp_http_address));

                config_emulator.mcp_http_address = gui_mcp_http_address;
                emu_mcp_set_transport(1, config_emulator.mcp_tcp_port, config_emulator.mcp_http_address.c_str());
                emu_mcp_start();
            }

            if (ImGui::MenuItem("Stop HTTP Server", "", false, http_running))
            {
                emu_mcp_stop();
            }

            ImGui::Separator();

            if (stdio_running)
                ImGui::TextColored(service_mcp_stdio_color, "STDIO mode active");
            else if (http_running)
                ImGui::TextColored(service_mcp_http_color, "Listening on %s:%d", emu_mcp_get_http_address(),
                    emu_mcp_get_http_port());
            else
                ImGui::TextColored(red, "Stopped");

            ImGui::Separator();

            ImGui::Text("HTTP Address:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120);

            if (ImGui::InputText("##mcp_address", gui_mcp_http_address, IM_ARRAYSIZE(gui_mcp_http_address), ImGuiInputTextFlags_AutoSelectAll))
                config_emulator.mcp_http_address = gui_mcp_http_address;

            ImGui::Text("HTTP Port:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(50);

            if (ImGui::InputInt("##mcp_port", &config_emulator.mcp_tcp_port, 0, 0))
            {
                if (config_emulator.mcp_tcp_port < 1)
                    config_emulator.mcp_tcp_port = 1;

                if (config_emulator.mcp_tcp_port > 65535)
                    config_emulator.mcp_tcp_port = 65535;
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("GDB Server", config_debug.debug))
        {
            bool gdb_running = emu_gdb_is_running();

            if (ImGui::MenuItem("Start Server", "", false, !gdb_running))
            {
                if (!emu_gdb_start(config_debug.gdb_port, false))
                    gui_notify(gui_NotificationError, ICON_MD_BUG_REPORT, "Unable to start the GDB server", NULL, "gdb");
            }

            if (ImGui::MenuItem("Stop Server", "", false, gdb_running))
            {
                emu_gdb_stop();
            }

            ImGui::Separator();

            if (gdb_running && emu_gdb_is_connected())
                ImGui::TextColored(service_mcp_stdio_color, "Debugger connected on 127.0.0.1:%d", emu_gdb_get_port());
            else if (gdb_running)
                ImGui::TextColored(service_mcp_http_color, "Listening on 127.0.0.1:%d", emu_gdb_get_port());
            else
                ImGui::TextColored(red, "Stopped");

            ImGui::Separator();

            ImGui::Text("Port:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(50);

            if (ImGui::InputInt("##gdb_port", &config_debug.gdb_port, 0, 0))
                config_debug.gdb_port = CLAMP(config_debug.gdb_port, 1, 65535);

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Debug Output Screen", config_debug.debug))
        {
            ImGui::MenuItem("Show Output Screen", "", &config_debug.show_screen, config_debug.debug);

            if (ImGui::BeginMenu("Scale", config_debug.debug))
            {
                ImGui::PushItemWidth(200.0f);
                ImGui::SliderInt("##debug_scale", &config_debug.scale, 1, 10);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Aspect Ratio", config_debug.debug))
            {
                const char* ratios = "Square Pixels (1:1 PAR)\0Standard (4:3 DAR)\0Wide (16:9 DAR)\0Wide (16:10 DAR)\0\0";
                ImGui::PushItemWidth(get_combo_items_width(ratios));
                ImGui::Combo("##debug_ratio", &config_debug.ratio, ratios);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();
        ImGui::MenuItem("Show Disassembler", "", &config_debug.show_disassembler, config_debug.debug);
        ImGui::MenuItem("Show Memory Workspace", "", &config_debug.show_memory, config_debug.debug);
        ImGui::MenuItem("Show Trace Logger", "", &config_debug.show_trace_logger, config_debug.debug);
        ImGui::MenuItem("Show Profiler", "", &config_debug.show_profiler, config_debug.debug);
        ImGui::MenuItem("Show Rewind", "", &config_debug.show_rewind, config_debug.debug);

        ImGui::Separator();

        char cpu_menu[64];
        snprintf(cpu_menu, sizeof(cpu_menu), "%s###debug_cpu", gui_debug_i386_cpu_name());

        if (ImGui::BeginMenu(cpu_menu, config_debug.debug))
        {
            ImGui::MenuItem("Show Status", "", &config_debug.show_processor);
            ImGui::MenuItem("Show System Registers", "", &config_debug.show_processor_details);
            ImGui::MenuItem("Show Descriptor Tables", "", &config_debug.show_i386_descriptors);
            ImGui::MenuItem("Show Paging", "", &config_debug.show_i386_paging);
            ImGui::MenuItem("Show Call Stack", "", &config_debug.show_call_stack);
            ImGui::MenuItem("Show Breakpoints", "", &config_debug.show_breakpoints);
            ImGui::MenuItem("Show Symbols", "", &config_debug.show_symbols);
            ImGui::EndMenu();
        }

        char fpu_menu[64];
        snprintf(fpu_menu, sizeof(fpu_menu), "%s###debug_fpu", gui_debug_i386_fpu_name());

        if (ImGui::BeginMenu(fpu_menu, config_debug.debug))
        {
            ImGui::MenuItem("Show Status", "", &config_debug.show_x87);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("System", config_debug.debug))
        {
            ImGui::MenuItem("Show Interrupts", "", &config_debug.show_pic);
            ImGui::MenuItem("Show Timers", "", &config_debug.show_pit);
            ImGui::MenuItem("Show DMA", "", &config_debug.show_dma);
            ImGui::MenuItem("Show System Control", "", &config_debug.show_system_control);
            ImGui::MenuItem("Show RTC", "", &config_debug.show_rtc);
            ImGui::MenuItem("Show BIOS Log", "", &config_debug.show_bios_log);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Video", config_debug.debug))
        {
            ImGui::MenuItem("Show CGA and Hercules", "", &config_debug.show_cga);
            ImGui::MenuItem("Show CGA and Hercules Registers", "", &config_debug.show_cga_registers);
            ImGui::MenuItem("Show VGA", "", &config_debug.show_vga);
            ImGui::MenuItem("Show VGA Registers", "", &config_debug.show_vga_registers);
            ImGui::MenuItem("Show Cirrus Logic", "", &config_debug.show_cirrus);
            ImGui::MenuItem("Show Cirrus Registers", "", &config_debug.show_cirrus_registers);
            ImGui::MenuItem("Show Palettes", "", &config_debug.show_palettes);
            ImGui::MenuItem("Show VRAM Viewer", "", &config_debug.show_vram_viewer);
            ImGui::MenuItem("Show Voodoo", "", &config_debug.show_voodoo);
            ImGui::MenuItem("Show Voodoo Pipeline", "", &config_debug.show_voodoo_pipeline);
            ImGui::MenuItem("Show Voodoo Buffers", "", &config_debug.show_voodoo_buffers);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Audio", config_debug.debug))
        {
            ImGui::MenuItem("Show OPL", "", &config_debug.show_opl);
            ImGui::MenuItem("Show Sound Blaster", "", &config_debug.show_sound_blaster);
            ImGui::MenuItem("Show AWE32", "", &config_debug.show_awe32);
            ImGui::MenuItem("Show Gravis UltraSound", "", &config_debug.show_ultrasound);
            ImGui::MenuItem("Show MIDI", "", &config_debug.show_midi);
            ImGui::MenuItem("Show Sound Control", "", &config_debug.show_sound_control);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Input", config_debug.debug))
        {
            ImGui::MenuItem("Show Keyboard", "", &config_debug.show_keyboard);
            ImGui::MenuItem("Show Mouse and Joystick", "", &config_debug.show_mouse_joystick);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Communications", config_debug.debug))
        {
            ImGui::MenuItem("Show Serial Ports", "", &config_debug.show_serial_ports);
            ImGui::MenuItem("Show Parallel Port", "", &config_debug.show_parallel_port);
            ImGui::MenuItem("Show Network Card", "", &config_debug.show_network_card);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Floppy", config_debug.debug))
        {
            ImGui::MenuItem("Show Drives", "", &config_debug.show_floppy_drives);
            ImGui::MenuItem("Show Disk Viewer", "", &config_debug.show_disk_viewer);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("IDE", config_debug.debug))
        {
            ImGui::MenuItem("Show Controller", "", &config_debug.show_ide);
            ImGui::MenuItem("Show Disks", "", &config_debug.show_ide_disks);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("CD-ROM", config_debug.debug))
        {
            ImGui::MenuItem("Show TOC", "", &config_debug.show_cdrom_toc);
            ImGui::MenuItem("Show CD Audio", "", &config_debug.show_cdrom_audio);
            ImGui::MenuItem("Show Drive", "", &config_debug.show_cdrom_drive);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Program", config_debug.debug))
        {
            ImGui::MenuItem("Show Program", "", &config_debug.show_program);

            if (ImGui::MenuItem("Run Program Again", "", false, emu_game_is_open()))
                emu_dev_relaunch();

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Rebuilds the game's disk from its folder and runs its program through GDXDBG.");

            ImGui::EndMenu();
        }

        ImGui::Separator();

#if defined(__APPLE__) || defined(_WIN32)
        ImGui::MenuItem("Multi-Viewport", "", &config_debug.multi_viewport, config_debug.debug);

        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("RESTART REQUIRED");
            ImGui::NewLine();
            ImGui::Text("Enables docking of debug windows outside of main window.");
            ImGui::EndTooltip();
        }
#endif

        ImGui::Separator();

        if (ImGui::BeginMenu("Font", config_debug.debug))
        {
            if (ImGui::BeginMenu("Type"))
            {
                const char* types = "ProggyForever\0ProggyClean\0\0";
                ImGui::PushItemWidth(get_combo_items_width(types));

                if (ImGui::Combo("##font_type", &config_debug.font_type, types))
                {
                    gui_default_font = gui_default_fonts[config_debug.font_type][config_debug.font_size];
                }

                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Size"))
            {
                const char* sizes = "Small\0Medium\0Big\0Large\0\0";
                ImGui::PushItemWidth(get_combo_items_width(sizes));

                if (ImGui::Combo("##font_size", &config_debug.font_size, sizes))
                {
                    gui_default_font = gui_default_fonts[config_debug.font_type][config_debug.font_size];
                }

                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
#endif
}

static void menu_about(void)
{
    if (ImGui::BeginMenu("About"))
    {
        gui_in_use = true;

        if (ImGui::MenuItem("About " GDOX_TITLE " " GDOX_VERSION " ..."))
        {
            open_about = true;
        }

        ImGui::EndMenu();
    }
}

static void draw_mcp_status(void)
{
    bool video_recording = emu_is_video_recording();
    bool vgm_recording = emu_is_vgm_recording();
    bool mcp_running = emu_mcp_is_running();
    bool gdb_running = emu_gdb_is_running();
    char net_status[64];
    bool net_running = gui_network_get_status(net_status, sizeof(net_status));
    ImVec4 net_color;
    gui_network_get_status_color(&net_color);

    if (!video_recording && !vgm_recording && !mcp_running && !gdb_running && !net_running)
        return;

    const char* video_recording_status = "REC VIDEO";
    const char* vgm_recording_status = "REC VGM";
    char mcp_status[128];
    ImVec4 mcp_color = service_mcp_http_color;

    if (mcp_running)
    {
        int transport_mode = emu_mcp_get_transport_mode();

        if (transport_mode == 0)
        {
            snprintf(mcp_status, sizeof(mcp_status), "MCP: STDIO");
            mcp_color = service_mcp_stdio_color;
        }
        else
        {
            snprintf(mcp_status, sizeof(mcp_status), "MCP: HTTP (%s:%d)", emu_mcp_get_http_address(), emu_mcp_get_http_port());
        }
    }

    char gdb_status[64];
    ImVec4 gdb_color = emu_gdb_is_connected() ? service_mcp_stdio_color : service_mcp_http_color;
    snprintf(gdb_status, sizeof(gdb_status), "GDB: %d%s", emu_gdb_get_port(), emu_gdb_is_connected() ? " (CONNECTED)" : "");

    ImGuiStyle& style = ImGui::GetStyle();
    float spacing = style.ItemSpacing.x * 2.0f;
    float dot_radius = ImGui::GetFontSize() * 0.22f;
    float dot_width = (dot_radius * 2.0f) + style.ItemInnerSpacing.x;
    float text_width = 0.0f;

    if (video_recording)
        text_width += dot_width + ImGui::CalcTextSize(video_recording_status).x;
    if (vgm_recording)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += dot_width + ImGui::CalcTextSize(vgm_recording_status).x;
    }
    if (mcp_running)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += ImGui::CalcTextSize(mcp_status).x;
    }
    if (gdb_running)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += ImGui::CalcTextSize(gdb_status).x;
    }
    if (net_running)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += ImGui::CalcTextSize(net_status).x;
    }

    float status_x = ImGui::GetWindowWidth() - text_width - style.ItemSpacing.x - 10.0f;
    float cursor_x = ImGui::GetCursorPosX();

    if (status_x <= cursor_x + style.ItemSpacing.x)
        return;

    ImGui::SameLine(status_x);
    ImGui::AlignTextToFramePadding();

    if (video_recording)
        draw_recording_status(video_recording_status, video_recording_color, dot_radius, dot_width);

    if (vgm_recording)
    {
        if (video_recording)
            ImGui::SameLine(0.0f, spacing);

        draw_recording_status(vgm_recording_status, vgm_recording_color, dot_radius, dot_width);
    }

    if (mcp_running)
    {
        if (video_recording || vgm_recording)
            ImGui::SameLine(0.0f, spacing);

        ImGui::TextColored(mcp_color, "%s", mcp_status);
    }

    if (gdb_running)
    {
        if (video_recording || vgm_recording || mcp_running)
            ImGui::SameLine(0.0f, spacing);

        ImGui::TextColored(gdb_color, "%s", gdb_status);
    }

    if (net_running)
    {
        if (video_recording || vgm_recording || mcp_running || gdb_running)
            ImGui::SameLine(0.0f, spacing);

        ImGui::TextColored(net_color, "%s", net_status);
    }
}

static void draw_recording_status(const char* status, ImVec4 color, float dot_radius, float dot_width)
{
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + dot_width);
    ImGui::TextColored(color, "%s", status);

    ImVec2 text_min = ImGui::GetItemRectMin();
    ImVec2 text_max = ImGui::GetItemRectMax();
    ImVec2 dot_center = ImVec2(text_min.x - dot_width + dot_radius, (text_min.y + text_max.y) * 0.5f);
    ImGui::GetWindowDrawList()->AddCircleFilled(dot_center, dot_radius, ImGui::GetColorU32(color));
}

static void file_dialogs(void)
{
    gui_file_dialog_process_results();

    if (open_rom || gui_shortcut_open_rom)
    {
        gui_shortcut_open_rom = false;
        gui_file_dialog_open_rom();
    }

    if (open_state)
        gui_file_dialog_load_state();

    if (save_state)
        gui_file_dialog_save_state();

    if (save_screenshot)
        gui_file_dialog_save_screenshot();

    if (save_vgm)
        gui_file_dialog_save_vgm();

    if (save_video)
        gui_file_dialog_save_video();

    if (choose_savestates_path)
        gui_file_dialog_choose_savestate_path();

    if (choose_savefiles_path)
        gui_file_dialog_choose_savefiles_path();

    if (choose_mt32_path)
        gui_file_dialog_choose_mt32_path();

    if (choose_soundfont)
        gui_file_dialog_choose_soundfont();

    if (choose_screenshots_path)
        gui_file_dialog_choose_screenshot_path();

    if (choose_video_recordings_path)
        gui_file_dialog_choose_video_recording_path();

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (open_physical_cdrom)
        gui_popup_open_physical_cdrom();
#endif

    if (open_about)
    {
        gui_dialog_in_use = true;
        ImGui::OpenPopup("About " GDOX_TITLE);
    }

    if (open_load_defaults)
    {
        gui_dialog_in_use = true;
        ImGui::OpenPopup("Load Default Settings");
    }

    gui_popup_modal_about();
    gui_popup_modal_load_defaults();
    gui_floppy_popups();
    gui_hard_disks_popups();
    gui_game_popups();
    gui_network_popups();
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    gui_popup_modal_physical_cdrom();
#endif
}

static void gamepad_configuration_item(const char* text, int* button, int player)
{
    ImGui::Text("%s", text);
    ImGui::SameLine(140);

    const char* button_name = "";

    if (*button == SDL_GAMEPAD_BUTTON_INVALID)
    {
        button_name = "";
    }
    else if (*button >= 0 && *button < SDL_GAMEPAD_BUTTON_COUNT)
    {
        static const char* gamepad_names[21] = {"A", "B", "X" ,"Y", "BACK", "GUIDE", "START", "L3", "R3", "L1", "R1", "UP", "DOWN", "LEFT", "RIGHT", "MISC", "PAD1", "PAD2", "PAD3", "PAD4", "TOUCH"};
        button_name = gamepad_names[*button];
    }
    else if (*button >= GAMEPAD_VBTN_AXIS_BASE)
    {
        int axis = *button - GAMEPAD_VBTN_AXIS_BASE;

        if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER)
            button_name = "L2";
        else if (axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
            button_name = "R2";
        else
            button_name = "??";
    }

    char button_label[256];
    snprintf(button_label, sizeof(button_label), "%s##%p%d", button_name, (void*)button, player);

    if (ImGui::Button(button_label, ImVec2(70,0)))
    {
        gui_configured_button = button;
        ImGui::OpenPopup("Gamepad Configuration");
    }

    ImGui::SameLine();

    char remove_label[256];
    snprintf(remove_label, sizeof(remove_label), "X##rg%p%d", (void*)button, player);

    if (ImGui::Button(remove_label))
    {
        *button = SDL_GAMEPAD_BUTTON_INVALID;
    }
}

static void hotkey_configuration_item(const char* text, config_Hotkey* hotkey)
{
    ImGui::Text("%s", text);
    ImGui::SameLine(200);

    char button_label[256];
    snprintf(button_label, sizeof(button_label), "%s##%s", hotkey->str[0] != '\0' ? hotkey->str : "<None>", text);

    if (ImGui::Button(button_label, ImVec2(150,0)))
    {
        gui_configured_hotkey = hotkey;
        ImGui::OpenPopup("Hotkey Configuration");
    }

    ImGui::SameLine();

    char remove_label[256];
    snprintf(remove_label, sizeof(remove_label), "X##rh%s", text);

    if (ImGui::Button(remove_label))
    {
        hotkey->key = SDL_SCANCODE_UNKNOWN;
        hotkey->mod = SDL_KMOD_NONE;
        config_update_hotkey_string(hotkey);
    }
}

static void hotkey_configuration_menu(bool debug)
{
    for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
    {
        if (((hotkey_definitions[i].flags & HOTKEY_FLAG_DEBUG) != 0) != debug)
            continue;

        char label[64];
        snprintf(label, sizeof(label), "%s:", hotkey_definitions[i].label);
        hotkey_configuration_item(label, &config_hotkeys[i]);
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Reset to Defaults"))
        hotkeys_reset_defaults(debug);

    gui_popup_modal_hotkey();
}

static void gamepad_device_selector(int player)
{
    if (player < 0 || player >= GDOX_MAX_GAMEPADS)
        return;

    const int max_detected_gamepads = 32;
    SDL_JoystickID id_map[max_detected_gamepads];
    id_map[0] = 0;
    int count = 1;

    std::string items;
    items.reserve(4096);
    items.append("<None>");
    items.push_back('\0');
    float text_width = ImGui::CalcTextSize("<None>").x;

    Gamepad_Detected_Info detected[max_detected_gamepads];
    int num_detected = gamepad_get_detected(detected, max_detected_gamepads);

    SDL_JoystickID current_id = 0;

    if (IsValidPointer(gamepad_controller[player]))
        current_id = SDL_GetJoystickID(SDL_GetGamepadJoystick(gamepad_controller[player]));

    int selected = 0;

    for (int i = 0; i < num_detected && count < max_detected_gamepads; i++)
    {
        const char* name = detected[i].name;

        if (!IsValidPointer(name))
            name = "Unknown Gamepad";

        id_map[count] = detected[i].id;

        if (current_id == detected[i].id)
            selected = count;

        size_t len = strlen(detected[i].guid_str);
        const char* id_8 = detected[i].guid_str + (len > 8 ? len - 8 : 0);

        char label[192];
        snprintf(label, sizeof(label), "%s (ID: %s)", name, id_8);

        items.append(label);
        items.push_back('\0');
        text_width = MAX(text_width, ImGui::CalcTextSize(label).x);
        count++;
    }

    items.push_back('\0');

    char label[32];
    snprintf(label, sizeof(label), "##device_player%d", player + 1);

    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (ImGui::Combo(label, &selected, items.c_str()))
    {
        SDL_JoystickID instance_id = id_map[selected];
        gamepad_assign(player, instance_id);
    }

    ImGui::PopItemWidth();
}

static void menu_input_gamepad(int pad)
{
    char title[32];
    snprintf(title, sizeof(title), "Host Gamepad %d", pad + 1);

    if (!ImGui::BeginMenu(title))
        return;

    if (!gamepad_controller[pad])
        ImGui::TextDisabled("No gamepad detected");
    else
        ImGui::TextDisabled("Gamepad detected");

    ImGui::Separator();

    if (ImGui::BeginMenu("Device"))
    {
        gamepad_device_selector(pad);
        ImGui::EndMenu();
    }

    const char* section = GameDescriptor::GetGamepadSection(pad);
    int targets_source = Emu_Game_Source_User;

    for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        targets_source = MAX(targets_source, emu_game_get_source(section, k_gamepad_inputs[i].id));

    if (begin_game_menu("Use As", emu_game_get_source(section, "use")))
    {
        gamepad_choice_selector(pad, true);
        ImGui::EndMenu();
    }

    bool keys = gamepad_get_use(pad) == GDOX_GAMEPAD_USE_KEYS;
    ImGui::Separator();

    if (begin_game_menu("Key Mapping", targets_source, keys))
    {
        gui_gamepad_editor(pad);

        ImGui::EndMenu();
    }

    int mouse_source = emu_game_get_source(section, "mouse");

    if (begin_game_menu("Mouse", mouse_source, keys))
    {
        if (begin_game_menu("Move Mouse With", mouse_source))
        {
            gamepad_choice_selector(pad, false);
            ImGui::EndMenu();
        }

        ImGui::PushItemWidth(200.0f);
        const GDOX_Gamepad_Game* game = emu_game_get_gamepad(pad);
        int speed = IsValidPointer(game) ? game->mouse_speed : -1;
        int zone = IsValidPointer(game) ? game->mouse_dead_zone : -1;
        ImGui::BeginDisabled(speed >= 0);
        ImGui::SliderInt("##gamepad_mouse_speed", speed >= 0 ? &speed : &config_input_gamepad_keys[pad].mouse_speed,
            1, 15, "Speed = %d");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(zone >= 0);
        ImGui::SliderInt("##gamepad_mouse_dead_zone", zone >= 0 ? &zone : &config_input_gamepad_keys[pad].dead_zone,
            0, 50, "Dead Zone = %d%%");
        ImGui::EndDisabled();
        ImGui::PopItemWidth();
        ImGui::EndMenu();
    }

    if (pad == 0)
    {
        ImGui::Separator();

        if (ImGui::BeginMenu("Stick", !keys))
        {
            ImGui::MenuItem("Invert X Axis", "", &config_input_gamepad.gamepad_invert_x_axis);
            ImGui::MenuItem("Invert Y Axis", "", &config_input_gamepad.gamepad_invert_y_axis);
            ImGui::PushItemWidth(200.0f);
            ImGui::SliderInt("##dead_zone", &config_input_gamepad.gamepad_dead_zone, 0, 50, "Dead Zone = %d%%");
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Button Configuration", !keys))
        {
            ImGui::TextDisabled("Game Port Buttons");
            ImGui::Separator();
            gamepad_configuration_item("Button 1:", &config_input_gamepad.gamepad_buttons[0], 0);
            gamepad_configuration_item("Button 2:", &config_input_gamepad.gamepad_buttons[1], 0);
            gamepad_configuration_item("Button 3:", &config_input_gamepad.gamepad_buttons[2], 0);
            gamepad_configuration_item("Button 4:", &config_input_gamepad.gamepad_buttons[3], 0);

            gui_popup_modal_gamepad(0);

            ImGui::EndMenu();
        }
    }

    ImGui::Separator();

    if (ImGui::BeginMenu("Shortcut Configuration"))
    {
        ImGui::TextDisabled("Gamepad Shortcuts");
        ImGui::Separator();

        for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
        {
            if ((hotkey_definitions[i].flags & HOTKEY_FLAG_GAMEPAD) == 0)
                continue;

            char label[64];
            snprintf(label, sizeof(label), "%s:", hotkey_definitions[i].label);
            gamepad_configuration_item(label, &config_input_gamepad_shortcuts[pad].gamepad_shortcuts[i], pad);
        }

        gui_popup_modal_gamepad(pad);

        ImGui::EndMenu();
    }

    ImGui::EndMenu();
}

static void gamepad_choice_selector(int pad, bool use)
{
    int choices[GDOX_GAMEPAD_MOUSE_COUNT];
    const GDOX_Gamepad_Info* infos = use ? k_gamepad_uses : k_gamepad_mice;
    int count = 0;

    if (use)
    {
        choices[count++] = GDOX_GAMEPAD_USE_KEYS;
        choices[count++] = pad == 0 ? GDOX_GAMEPAD_USE_JOYSTICK : GDOX_GAMEPAD_USE_OFF;
    }
    else
    {
        for (int i = 0; i < GDOX_GAMEPAD_MOUSE_COUNT; i++)
            choices[count++] = i;
    }

    int current = use ? gamepad_get_use(pad) : gamepad_get_mouse(pad);
    int source = emu_game_get_source(GameDescriptor::GetGamepadSection(pad), use ? "use" : "mouse");
    char game_default[64];
    get_game_default_label(infos[use ? gamepad_get_base_use(pad) : gamepad_get_base_mouse(pad)].name, game_default,
        sizeof(game_default));
    float text_width = ImGui::CalcTextSize(game_default).x;

    for (int i = 0; i < count; i++)
        text_width = MAX(text_width, ImGui::CalcTextSize(infos[choices[i]].name).x);

    char label[32];
    snprintf(label, sizeof(label), "##gamepad_%s%d", use ? "use" : "mouse", pad + 1);
    ImGui::PushItemWidth(gui_get_combo_width(text_width));

    if (begin_game_combo(label, infos[current].name, source))
    {
        if (game_default_item(game_default, source))
        {
            if (use)
                gamepad_set_use(pad, -1);
            else
                gamepad_set_mouse(pad, -1);
        }

        for (int i = 0; i < count; i++)
        {
            if (!ImGui::Selectable(infos[choices[i]].name, current == choices[i]))
                continue;

            if (use)
                gamepad_set_use(pad, choices[i]);
            else
                gamepad_set_mouse(pad, choices[i]);
        }

        ImGui::EndCombo();
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();

        if (use)
        {
            ImGui::Text("Keyboard and Mouse: buttons press PC keys or click.");
            ImGui::Text("A stick or the D-pad moves the mouse.");

            if (pad == 0)
                ImGui::Text("Joystick: the game port joystick.");
        }
        else
        {
            ImGui::Text("The stick or D-pad that moves the PC's mouse.");
            ImGui::Text("It sends no keys.");
        }

        gui_draw_game_source_tooltip(source);
        ImGui::EndTooltip();
    }

    ImGui::PopItemWidth();
}

static void draw_savestate_slot_info(int slot)
{
    if (slot < 0 || slot >= 5)
        return;

    if (emu_savestates[slot].magic == GDOX_SAVESTATE_MAGIC)
    {
        if (emu_savestates[slot].version < GDOX_SAVESTATE_MIN_VERSION || emu_savestates[slot].version > GDOX_SAVESTATE_VERSION)
        {
            ImGui::TextColored(red, "This savestate is from an older version and will not work");

            if (emu_savestates[slot].emu_build[0] != 0)
            {
                ImGui::TextColored(red, "Use %s - %s", GDOX_TITLE, emu_savestates[slot].emu_build);
            }

            ImGui::Separator();
        }

        ImGui::Text("%s", emu_savestates[slot].rom_name);
        char date[64];
        get_date_time_string(emu_savestates[slot].timestamp, date, sizeof(date));
        ImGui::Text("%s", date);

        if (IsValidPointer(emu_savestates_screenshots[slot].data))
        {
            float width = (float)emu_savestates_screenshots[slot].width;
            float height = (float)emu_savestates_screenshots[slot].height;
            ImGui::Image((ImTextureID)(intptr_t)ogl_renderer_emu_savestates, ImVec2(320.0f, 240.0f),
                ImVec2(0, 0), ImVec2(width / (float)SYSTEM_TEXTURE_WIDTH, height / (float)SYSTEM_TEXTURE_HEIGHT));
        }
    }
    else
    {
        ImGui::TextColored(gray, "Slot %d is empty", slot + 1);
    }
}
