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

#define EMU_IMPORT
#include "emu.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <math.h>
#include <new>
#include <string.h>
#include <string>
#include <thread>
#include <vector>
#include "config.h"
#include "debug/gui_debug_trace_logger.h"
#include "debug/gui_debug.h"
#include "emu_floppy.h"
#include "emu_game.h"
#include "emu_dev.h"
#include "gdb/gdb_server.h"
#include "gdb/gdb_target.h"
#include "osd/osd_font.h"
#include "video/mc6845.h"
#include "media/media_file.h"
#include "emu_hard_disk.h"
#include "emu_net.h"
#include "emu_midi.h"
#include "emu_synth.h"
#include "events.h"
#include "gui_notifications.h"
#include "gui_game.h"
#include "input_macro.h"
#include "mcp/mcp_manager.h"
#include "rewind.h"
#include "runahead.h"
#include "sound_queue.h"
#include "utils.h"
#include "video_recorder.h"
#include "ogl_renderer.h"
#include "video/video.h"
#include "video/voodoo.h"
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
#include "cdrom/cdrom_drive.h"
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(_WIN32)
#define STBIW_WINDOWS_UTF8
#endif
#include "stb_image_write.h"

enum Loading_State
{
    Loading_State_None = 0,
    Loading_State_Loading,
    Loading_State_Finished
};

enum Loading_Request_Type
{
    Loading_Request_File = 0,
    Loading_Request_PhysicalCdRom,
    Loading_Request_Task,
    Loading_Request_Game
};

static GeardoxCore* geardox = NULL;
static s16* audio_buffer = NULL;
static u8* rgba_frame_buffer = NULL;
static bool audio_enabled = true;
static McpManager* mcp_manager = NULL;
static GdbServer* gdb_server = NULL;
static GdbTarget* gdb_target = NULL;
static Uint64 rewind_last_counter = 0;
static bool video_recording_output = false;
static bool emu_debug_step_start = false;

static bool debug_start_override = false;
static bool debug_start_override_paused = false;

static std::atomic<int> loading_state(Loading_State_None);
static std::thread loading_thread;
static bool loading_thread_active = false;
static bool loading_result = false;
static char loading_file_path[GDOX_MAX_PATH] = { };
static std::string loading_cdrom_label;
static Loading_Request_Type loading_request_type = Loading_Request_File;
static void (*loading_task)(void) = NULL;
static std::vector<std::string> cdrom_playlist;
static int cdrom_playlist_index = -1;
static int cmos_model = -1;
static std::string key_map_path;
static std::string global_key_map_path;
static std::string key_map_game_keys;

static void load_media_thread_func(void);
static void reset_mcp_audio(void);
static void reset_buffers(void);
static void set_debug_start_state(void);
static void leave_breakpoint(void);
static void reset_run_state(void);
static void on_machine_changed(void);
static void gdb_program_event(void* context, u8 type);
static const char* get_savestates_dir(void);
static void get_video_recording_size(const GDOX_Runtime_Info& runtime, int* width, int* height);
static void reset_rewind_timing(void);
static double get_rewind_pop_seconds(void);
static bool unload_media(void);
static std::string get_state_path(int index);
static bool is_physical_cdrom(void);
static std::string get_content_path(void);
static void restore_state_frame(const char* path, int index);
static void after_state_loaded(const char* path, int index);
static bool get_cmos_path(int model, char* path, size_t path_size);
static void load_cmos(int model);
static void save_cmos(void);
static void sync_cmos(void);
static void notify_machine(bool starting_game = false);
static void notify_turbo(void);
static bool restart_for_state(const char* path, int index);
static void update_key_map(void);
static std::string get_key_map_path(std::string* title);
static std::string get_global_key_map_path(void);
static void save_key_map(void);
static bool init_debug(void);
static void destroy_debug(void);
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
static void stop_physical_cdrom_after_error(void);
#endif

static GDOX_Machine_Config state_machine;
static std::string state_machine_content;
static std::string state_machine_differences;
static std::string state_pending_path;
static int state_pending_index = -1;
static bool state_pending = false;

bool emu_init(bool host_audio)
{
    size_t frame_buffer_size = (size_t)GDOX_MAX_FRAME_BUFFER_WIDTH * GDOX_MAX_FRAME_BUFFER_HEIGHT * 4;
    emu_frame_buffer = new (std::nothrow) u8[frame_buffer_size];
    audio_buffer = new (std::nothrow) s16[GDOX_AUDIO_BUFFER_SIZE];

    if (!IsValidPointer(emu_frame_buffer) || !IsValidPointer(audio_buffer))
    {
        Error("Unable to allocate emulator buffers");
        SafeDeleteArray(emu_frame_buffer);
        SafeDeleteArray(audio_buffer);
        return false;
    }

    reset_buffers();

    if (!init_debug())
    {
        Error("Unable to allocate debugger buffers");
        destroy_debug();
        SafeDeleteArray(emu_frame_buffer);
        SafeDeleteArray(audio_buffer);
        return false;
    }

    geardox = new (std::nothrow) GeardoxCore();

    if (!IsValidPointer(geardox))
    {
        Error("Unable to allocate Geardox core");
        destroy_debug();
        SafeDeleteArray(emu_frame_buffer);
        SafeDeleteArray(audio_buffer);
        return false;
    }

    geardox->Init();
    geardox->GetMedia()->SetTempPath(config_temp_path);
    geardox->SetHardDiskMarkFolder(emu_get_save_folder(Save_Folder_Disks, NULL).c_str());
    emu_floppy_init();

    emu_host_audio_enabled = host_audio;
    if (emu_host_audio_enabled)
        sound_queue_init();

    emu_net_init();

    if (emu_host_audio_enabled)
        emu_midi_init();

    emu_synth_init();
    emu_midi_update_port();

    for (int i = 0; i < 5; i++)
        InitPointer(emu_savestates_screenshots[i].data);

    emu_savestates_generation = 0;
    emu_debug_command = Debug_Command_None;
    emu_debug_pc_changed = false;
    emu_debug_step_frames_pending = 0;
    emu_debug_disable_breakpoints = false;
    emu_debug_breakpoint_stops = 0;
    rewind_init();
    runahead_init();

    mcp_manager = new (std::nothrow) McpManager();

    if (!IsValidPointer(mcp_manager))
    {
        runahead_destroy();
        rewind_destroy();
        emu_midi_destroy();
        emu_net_destroy();
        sound_queue_destroy();
        SafeDelete(geardox);
        destroy_debug();
        SafeDeleteArray(audio_buffer);
        SafeDeleteArray(emu_frame_buffer);
        return false;
    }

    mcp_manager->Init(geardox);
    emu_dev_init();
    gdb_server = new GdbServer();
    gdb_target = new GdbTarget();
    gdb_target->Init(geardox, gdb_server);
    emu_dev_set_listener(gdb_target, gdb_program_event);

    emu_frame_counter = 0;
    emu_video_frame_counter = 0;
    emu_audio_sync = true;
    emu_audio_rate_control = false;
    emu_audio_ratio = 1.0f;
    audio_enabled = true;
    return true;
}

void emu_destroy(void)
{
    emu_dev_destroy();
    emu_dev_set_listener(NULL, NULL);

    emu_gdb_stop();
    SafeDelete(gdb_target);
    SafeDelete(gdb_server);

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    loading_state.store(Loading_State_None);
    emu_stop_vgm_recording();
    emu_stop_video_recording();

    if (IsValidPointer(geardox))
    {
        geardox->GetVirtualKeyboard()->Close();
        geardox->GetKeyMapper()->Close();
        save_key_map();
    }

    emu_game_close(true);

    if (!emu_floppy_flush())
        Error("Unable to save one or more floppy disks on exit");

    save_cmos();

    if (!emu_hard_disk_flush())
        Error("Unable to save one or more hard disks on exit");

    runahead_destroy();
    rewind_destroy();
    SafeDelete(mcp_manager);
    emu_net_destroy();
    emu_midi_destroy();
    sound_queue_destroy();
    SafeDelete(geardox);
    destroy_debug();
    SafeDeleteArray(audio_buffer);
    SafeDeleteArray(emu_frame_buffer);
    SafeDeleteArray(rgba_frame_buffer);

    for (int i = 0; i < 5; i++)
        SafeDeleteArray(emu_savestates_screenshots[i].data);
}

void emu_update(void)
{
    if (loading_state.load() != Loading_State_None)
    {
        emu_net_update(true);
        return;
    }

    emu_net_update(false);
    emu_mcp_pump_commands();

    if (loading_state.load() != Loading_State_None)
        return;

    emu_dev_update();

    if (IsValidPointer(gdb_target))
        gdb_target->Pump();

    if (loading_state.load() != Loading_State_None)
        return;

    input_macro_update(Input_Macro_Owner_GUI);

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (geardox->GetMedia()->HasPhysicalCdRomError())
    {
        stop_physical_cdrom_after_error();
        return;
    }
#endif

    if (emu_is_empty())
    {
        geardox->GetVirtualKeyboard()->Close();
        geardox->GetKeyMapper()->Close();
        update_key_map();
        emu_midi_idle();
        return;
    }

    update_key_map();
    geardox->GetAudio()->EnableChannelScopes(config_debug.debug && config_debug.show_opl);

    int sample_count = 0;

    if (geardox->GetKeyMapper()->IsOpen())
    {
        geardox->RunToFrame(emu_frame_buffer, audio_buffer, &sample_count);
        emu_frame_stale = false;
        emu_video_frame_counter++;
        memset(audio_buffer, 0, GDOX_AUDIO_QUEUE_SIZE * sizeof(s16));
        sound_queue_write(audio_buffer, GDOX_AUDIO_QUEUE_SIZE, false);
        emu_midi_idle();
        return;
    }

    bool frame_executed = false;
    bool frame_completed = false;

    if (rewind_is_active())
    {
        emu_midi_rewind();
        double seconds = get_rewind_pop_seconds();

        if ((seconds > 0.0) && rewind_pop(seconds))
            emu_video_frame_counter++;

        int silence_count = GDOX_AUDIO_QUEUE_SIZE;
        memset(audio_buffer, 0, silence_count * sizeof(s16));
        sound_queue_write(audio_buffer, silence_count, false);
        return;
    }

    reset_rewind_timing();

    if (config_debug.debug)
    {
        bool stopped = false;
        bool breakpoint_hit = false;
        bool frames_stepped = false;

        runahead_stop();

        if (emu_debug_command != Debug_Command_None && !geardox->IsPaused())
        {
            GeardoxCore::GDOX_Debug_Run debug_run;

            debug_run.step_debugger = emu_debug_command == Debug_Command_Step;
            debug_run.step_over = emu_debug_command == Debug_Command_StepOver;
            debug_run.step_start = emu_debug_step_start;
            debug_run.stop_on_breakpoint = !emu_debug_disable_breakpoints;
            debug_run.stop_on_run_to_breakpoint = true;
            debug_run.skip_interrupts_on_step = config_debug.step_skip_interrupts && emu_debug_command == Debug_Command_Step;
            debug_run.stopped = false;
            debug_run.breakpoint_hit = false;

            emu_midi_begin_frame();
            rewind_commit_seek();

            GdbTarget::BreakpointScope breakpoints(gdb_target);
            GDOX_Run_Result result = geardox->RunToFrame(emu_frame_buffer, audio_buffer, &sample_count, &debug_run);
            frame_executed = result != GDOX_RUN_NOT_READY;
            frame_completed = result == GDOX_RUN_FRAME_READY && !debug_run.stopped;
            stopped = debug_run.stopped;
            breakpoint_hit = debug_run.breakpoint_hit;

            if (result == GDOX_RUN_FRAME_READY)
                emu_debug_step_start = false;
        }

        // Frame steps run whole frames with breakpoints active; a breakpoint ends the remaining frames
        if (stopped)
            emu_debug_step_frames_pending = 0;
        else if (emu_debug_command == Debug_Command_StepFrame && frame_completed)
        {
            emu_debug_step_frames_pending--;
            frames_stepped = emu_debug_step_frames_pending <= 0;
        }

        if (stopped && breakpoint_hit)
            emu_debug_breakpoint_stops++;

        // Steps keep running frames until the core reports where they stop
        if (stopped || frames_stepped)
        {
            emu_debug_command = Debug_Command_None;
            emu_debug_step_frames_pending = 0;
            emu_debug_pc_changed = true;

            if (config_debug.dis_look_ahead_count > 0)
                geardox->GetI386()->DisassembleAhead(config_debug.dis_look_ahead_count);
        }
    }
    else if (!geardox->IsPaused())
    {
        emu_midi_begin_frame();
        rewind_commit_seek();

        GDOX_Run_Result result = GDOX_RUN_NOT_READY;
        int runahead = geardox->GetFirmware()->IsReady() ? runahead_get_frames() : 0;

        if (runahead > 0)
        {
            runahead_run(runahead, emu_frame_buffer, audio_buffer, &sample_count);
            result = GDOX_RUN_FRAME_READY;
        }
        else
        {
            runahead_stop();
            result = geardox->RunToFrame(emu_frame_buffer, audio_buffer, &sample_count);
        }

        frame_executed = result != GDOX_RUN_NOT_READY;
        frame_completed = result == GDOX_RUN_FRAME_READY;
    }

    emu_debug_update();

    if (frame_executed)
    {
        if (frame_completed)
        {
            emu_frame_counter++;
            emu_video_frame_counter++;
            emu_frame_stale = false;
            emu_floppy_update();
            emu_hard_disk_update();
        }

        rewind_push(frame_completed);

        if (emu_mcp_is_running())
            mcp_manager->GetAudio().Push(audio_buffer, sample_count, emu_frame_counter, frame_completed);

        if (video_recorder_is_recording())
        {
            video_recorder_add_audio(audio_buffer, sample_count);

            if (frame_completed)
            {
                if (video_recording_output)
                    emu_video_recording_frame_pending = true;
                else
                {
                    GDOX_Runtime_Info runtime;
                    emu_get_runtime(runtime);
                    const u8* rgba = emu_get_rgba_frame(runtime.screen_width, runtime.screen_height);

                    if (IsValidPointer(rgba))
                        video_recorder_add_video(rgba, runtime.screen_width, runtime.screen_height, 4);
                }
            }
        }
    }

    if (sample_count > 0 && !geardox->IsPaused())
        sound_queue_write(audio_buffer, sample_count, emu_audio_sync, emu_audio_rate_control, emu_audio_ratio, !emu_audio_sync);
    else if (geardox->IsPaused())
    {
        int silence_count = GDOX_AUDIO_QUEUE_SIZE;
        memset(audio_buffer, 0, silence_count * sizeof(s16));
        sound_queue_write(audio_buffer, silence_count, false);
    }

    if (frame_executed)
        emu_midi_end_frame(sample_count);
    else
        emu_midi_idle();

    emu_net_update(false);

    if (emu_game_update())
        return;

    if (!geardox->IsPoweredOn())
    {
        reset_run_state();
        update_savestates_data();
        gui_notify(gui_NotificationInfo, ICON_MD_POWER_SETTINGS_NEW, "Powered off by software", NULL, "power");
    }
}

void emu_load_media_async(const char* file_path)
{
    if (!IsValidPointer(file_path) || file_path[0] == '\0' || loading_state.load() != Loading_State_None)
    {
        return;
    }

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    gui_debug_trace_logger_reset("media_change");
    strncpy_fit(loading_file_path, file_path, sizeof(loading_file_path));
    loading_cdrom_label.clear();

    if (emu_game_is_open())
    {
        GameDisk* disk = emu_game_get_disk();
        const std::vector<std::string>& cds = disk->GetCdRoms();

        if (std::find(cds.begin(), cds.end(), trim_trailing_separators(file_path)) != cds.end())
            loading_cdrom_label = disk->GetCdRomLabel();
    }

    loading_request_type = Loading_Request_File;
    loading_result = false;
    loading_state.store(Loading_State_Loading);
    loading_thread = std::thread(load_media_thread_func);
    loading_thread_active = true;
}

std::string emu_get_save_folder(Save_Folder folder, const char* content)
{
    static const char* const k_save_folders[] = { "Games", "Disks", "CMOS", "Key Maps" };
    Directory_Location location = (Directory_Location)config_emulator.savefiles_dir_option;

    if ((location == Directory_Location_ROM) && (folder == Save_Folder_Disks) && IsValidPointer(content) &&
        (content[0] != 0) && !starts_with_no_case(path_forward_slashes(content), path_forward_slashes(config_temp_path)))
        return path_directory(content);

    std::string path = location == Directory_Location_Custom ? config_emulator.savefiles_path :
        std::string(config_default_save_files_path);
    append_path_component(path, k_save_folders[folder]);
    return path;
}

void emu_load_task_async(void (*task)(void))
{
    if (!IsValidPointer(task) || (loading_state.load() != Loading_State_None))
        return;

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    loading_task = task;
    loading_request_type = Loading_Request_Task;
    loading_result = false;
    loading_state.store(Loading_State_Loading);
    loading_thread = std::thread(load_media_thread_func);
    loading_thread_active = true;
}

void emu_load_game_async(void)
{
    if (loading_state.load() != Loading_State_None)
        return;

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    gui_debug_trace_logger_reset("media_change");
    loading_request_type = Loading_Request_Game;
    loading_result = false;
    loading_state.store(Loading_State_Loading);
    loading_thread = std::thread(load_media_thread_func);
    loading_thread_active = true;
}

void emu_load_physical_cdrom_async(const char* device_id)
{
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (!IsValidPointer(device_id) || device_id[0] == '\0' || loading_state.load() != Loading_State_None)
    {
        Debug("Ignoring physical CD-ROM async load request while another media load is active");
        return;
    }

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    gui_debug_trace_logger_reset("media_change");
    Log("Queueing physical CD-ROM async load: %s", device_id);
    strncpy_fit(loading_file_path, device_id, sizeof(loading_file_path));
    loading_request_type = Loading_Request_PhysicalCdRom;
    loading_result = false;
    loading_state.store(Loading_State_Loading);
    loading_thread = std::thread(load_media_thread_func);
    loading_thread_active = true;
#else
    UNUSED(device_id);
#endif
}

bool emu_is_media_loading(void)
{
    return loading_state.load() == Loading_State_Loading;
}

bool emu_is_chd_parent_missing(void)
{
    return (loading_request_type == Loading_Request_File) && !loading_result && geardox->GetMedia()->IsChdParentMissing();
}

bool emu_finish_media_loading(void)
{
    if (loading_state.load() != Loading_State_Finished)
        return false;

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    loading_state.store(Loading_State_None);

    if ((loading_request_type == Loading_Request_Task) || (loading_request_type == Loading_Request_Game))
        return loading_result;

    if (!loading_result)
    {
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
        if (loading_request_type == Loading_Request_PhysicalCdRom)
            Debug("Physical CD-ROM async load failed: %s", loading_file_path);
#endif
        return false;
    }

    reset_mcp_audio();

    emu_audio_reset();
    update_savestates_data();
    rewind_reset();
    return true;
}

void emu_set_joystick_state(const GDOX_Joystick_State& state)
{
    if (IsValidPointer(geardox))
        geardox->GetInput()->SetJoystickState(state);
}

bool emu_key_pressed(GDOX_Keys key)
{
    return IsValidPointer(geardox) && geardox->KeyPressed(key);
}

void emu_key_released(GDOX_Keys key)
{
    if (IsValidPointer(geardox))
        geardox->KeyReleased(key);
}

void emu_host_key_pressed(int usage)
{
    if (IsValidPointer(geardox))
        geardox->HostKeyPressed((u16)usage);
}

void emu_host_key_released(int usage)
{
    if (IsValidPointer(geardox))
        geardox->HostKeyReleased((u16)usage);
}

void emu_release_all_host_keys(void)
{
    if (IsValidPointer(geardox))
        geardox->ReleaseAllHostKeys();
}

void emu_host_hotkey_used(void)
{
    if (IsValidPointer(geardox))
        geardox->DiscardDeferredHostKeys();
}

int emu_get_built_in_key(int usage)
{
    if (!IsValidPointer(geardox) || !KeyMap::IsHostKey((u16)usage))
        return GDOX_KEY_NONE;

    const GDOX_Key_Map_Entry& entry = geardox->GetKeyMap()->GetLayerEntry(GDOX_KEY_MAP_BUILT_IN, (u16)usage);
    return (entry.set && (entry.count > 0)) ? (int)entry.keys[0] : (int)GDOX_KEY_NONE;
}

void emu_gamepad_update(int pad, const GDOX_Gamepad_State& state, const GDOX_Gamepad_Mapping& mapping)
{
    if (IsValidPointer(geardox))
        geardox->GetGamepadKeys()->Update(pad, state, mapping);
}

bool emu_has_pointer(void)
{
    return IsValidPointer(geardox) && !emu_is_empty() && (geardox->GetMachineConfig().mouse != GDOX_MOUSE_NONE);
}

bool emu_virtual_keyboard_is_open(void)
{
    return IsValidPointer(geardox) && geardox->GetVirtualKeyboard()->IsOpen();
}

void emu_virtual_keyboard_toggle(int pad)
{
    if (emu_is_empty() || emu_key_mapper_is_open())
        return;

    VirtualKeyboard* keyboard = geardox->GetVirtualKeyboard();
    keyboard->Toggle(pad);

    if (keyboard->IsOpen())
    {
        events_release_mouse();
        geardox->GetGamepadKeys()->Release(pad);
        if (pad == 0)
        {
            GDOX_Joystick_State state = { };
            emu_set_joystick_state(state);
        }
    }
}

bool emu_key_mapper_is_open(void)
{
    return IsValidPointer(geardox) && geardox->GetKeyMapper()->IsOpen();
}

void emu_key_mapper_toggle(void)
{
    if (!IsValidPointer(geardox))
        return;

    KeyMapper* mapper = geardox->GetKeyMapper();

    if (mapper->IsOpen())
    {
        mapper->Close();
        save_key_map();
        return;
    }

    if (emu_is_empty())
        return;

    update_key_map();
    geardox->GetVirtualKeyboard()->Close();
    mapper->SetHotkeyNames(config_hotkeys[config_HotkeyIndex_KeyboardMapper].str,
        config_hotkeys[config_HotkeyIndex_KeyMapping].str);
    mapper->Open();
}

void emu_key_mapper_set_pointer(int x, int y)
{
    if (IsValidPointer(geardox))
        geardox->GetKeyMapper()->SetPointer(x, y);
}

void emu_key_mapper_set_buttons(u8 buttons)
{
    if (!IsValidPointer(geardox))
        return;

    KeyMapper* mapper = geardox->GetKeyMapper();
    mapper->SetPointerButtons(buttons);

    if (!mapper->IsOpen())
        save_key_map();
}

bool emu_key_mapping_is_enabled(void)
{
    return !IsValidPointer(geardox) || geardox->GetKeyMap()->IsEnabled();
}

void emu_key_mapping_toggle(void)
{
    if (IsValidPointer(geardox))
        geardox->GetKeyMap()->SetEnabled(!geardox->GetKeyMap()->IsEnabled());
}

const char* emu_key_map_get_path(void)
{
    return key_map_path.c_str();
}

const char* emu_key_map_get_global_path(void)
{
    return global_key_map_path.c_str();
}

void emu_key_map_save(void)
{
    if (IsValidPointer(geardox))
        save_key_map();
}

void emu_set_mouse_delta(int x, int y)
{
    if (IsValidPointer(geardox))
        geardox->GetInput()->SetMouseDelta(x, y);
}

void emu_set_mouse_buttons(u8 buttons)
{
    if (IsValidPointer(geardox))
        geardox->GetInput()->SetMouseButtons(buttons);
}

void emu_clear_mouse(void)
{
    if (IsValidPointer(geardox))
        geardox->GetInput()->ClearMouseInput();
}

void emu_pause(void)
{
    if (IsValidPointer(geardox))
        geardox->Pause(true);
}

void emu_resume(void)
{
    if (IsValidPointer(geardox))
        geardox->Pause(false);
}

bool emu_is_paused(void)
{
    return IsValidPointer(geardox) && geardox->IsPaused();
}

bool emu_is_debug_idle(void)
{
    return config_debug.debug && emu_debug_command == Debug_Command_None;
}

bool emu_is_empty(void)
{
    if (loading_state.load() != Loading_State_None)
        return true;

    return !IsValidPointer(geardox) || !geardox->IsPoweredOn();
}

// Unlike emu_is_empty a running machine stays powered on while a disc swap loads
bool emu_is_powered_on(void)
{
    return IsValidPointer(geardox) && geardox->IsPoweredOn();
}

bool emu_power_on(bool starting_game)
{
    if (!IsValidPointer(geardox) || loading_state.load() != Loading_State_None)
        return false;

    if (emu_game_is_detached() && !emu_game_close_detached())
        return false;

    gui_debug_trace_logger_reset("power");
    sync_cmos();
    geardox->SetHardDiskMarkFolder(emu_get_save_folder(Save_Folder_Disks, NULL).c_str());
    emu_hard_disk_boot_default();

    if (!geardox->PowerOn())
        return false;

    emu_update_joystick_type();
    notify_machine(starting_game);
    notify_turbo();
    emu_floppy_check_drives();
    reset_run_state();
    gui_debug_sync_session();
    set_debug_start_state();
    update_savestates_data();
    return true;
}

void emu_power_off(void)
{
    if (!IsValidPointer(geardox) || loading_state.load() != Loading_State_None)
        return;

    gui_debug_trace_logger_reset("power");
    geardox->PowerOff();
    save_cmos();
    reset_run_state();
    update_savestates_data();
}

bool emu_reset(void)
{
    if (!IsValidPointer(geardox))
        return false;

    bool powered = emu_is_powered_on();

    if (emu_game_is_detached())
    {
        if (!emu_game_close_detached())
            return false;

        if (powered)
            return emu_power_on();
    }

    gui_debug_trace_logger_reset("reset");
    sync_cmos();
    geardox->ResetMedia();
    emu_update_joystick_type();
    notify_machine();
    notify_turbo();
    emu_floppy_check_drives();
    reset_run_state();
    gui_debug_sync_session();
    set_debug_start_state();
    return true;
}

bool emu_cdrom_playlist_load(const char* path, bool* floppies)
{
    emu_cdrom_playlist_clear();

    std::string text;

    if (!MediaFile::ReadFile(path, k_media_file_no_limit, &text, true))
        return false;

    std::vector<Media::PlaylistEntry> entries;

    if (!Media::ParsePlaylist(path, text.c_str(), text.size(), entries))
        return false;

    bool others = false;

    for (size_t i = 0; i < entries.size(); i++)
    {
        const char* entry = entries[i].path.c_str();

        if (entries[i].save_disk)
            continue;

        if (ends_with_no_case(entry, ".m3u") || emu_floppy_is_image(entry))
            others = true;
        else
            cdrom_playlist.push_back(entries[i].path);
    }

    if (IsValidPointer(floppies))
        *floppies = others;

    return !cdrom_playlist.empty();
}

void emu_cdrom_playlist_clear(void)
{
    cdrom_playlist.clear();
    cdrom_playlist_index = -1;
}

bool emu_cdrom_playlist_select(const char* path)
{
    std::string target = trim_trailing_separators(path);

    for (size_t i = 0; i < cdrom_playlist.size(); i++)
    {
        if (trim_trailing_separators(cdrom_playlist[i]) == target)
        {
            cdrom_playlist_index = (int)i;
            return true;
        }
    }

    return false;
}

int emu_cdrom_playlist_get_count(void)
{
    return (int)cdrom_playlist.size();
}

int emu_cdrom_playlist_get_index(void)
{
    return cdrom_playlist_index;
}

const char* emu_cdrom_playlist_get_path(int index)
{
    return (index >= 0) && (index < (int)cdrom_playlist.size()) ? cdrom_playlist[index].c_str() : NULL;
}

const char* emu_cdrom_playlist_get_name(int index)
{
    const char* path = emu_cdrom_playlist_get_path(index);

    if (!IsValidPointer(path))
        return NULL;

    const char* name = path + strlen(path);

    while ((name > path) && (name[-1] != '/') && (name[-1] != '\\'))
        name--;

    return name;
}

bool emu_eject_media(void)
{
    if (loading_state.load() != Loading_State_None)
    {
        Debug("Ignoring media eject request while media is loading");
        return false;
    }

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (geardox->GetMedia()->IsPhysicalCdRom())
    {
        char device_id[256];
        strncpy_fit(device_id, geardox->GetMedia()->GetPhysicalCdRomDeviceId(), sizeof(device_id));
        unload_media();

        Log("Ejecting physical CD-ROM: %s", device_id);
        bool ejected = CdRomDrive::Eject(device_id);
        Debug("Physical CD-ROM eject finished: %s (%s)", device_id, ejected ? "success" : "failure");
        return ejected;
    }
#endif

    return unload_media();
}

void emu_set_preload_cdrom(bool enabled)
{
    if (IsValidPointer(geardox))
        geardox->GetMedia()->PreloadCdRom(enabled);
}

void emu_apply_bios_settings(void)
{
    if (!IsValidPointer(geardox))
        return;

    geardox->SetBootMenu(config_emulator.bios_boot_menu);
    geardox->SetDebugConsole(config_emulator.bios_debug_console, config_emulator.bios_log);
}

// The debugger only steps the interpreter while a breakpoint, a trace, the profiler or a step needs it
void emu_set_dynarec(bool enabled)
{
    if (!IsValidPointer(geardox))
        return;

    geardox->GetI386()->EnableDynarec(enabled);

    if (enabled && !geardox->GetI386()->IsDynarecEnabled())
        Log("Dynarec unavailable, the CPU runs in the interpreter");
}

// The board's Turbo button acts at once and stays where it was left
void emu_set_turbo(bool turbo)
{
    if (!emu_game_is_open())
        config_machine.turbo = turbo;

    if (IsValidPointer(geardox))
        geardox->SetTurbo(turbo);
}

void emu_set_voodoo_thread(bool enabled)
{
    if (IsValidPointer(geardox))
        geardox->GetVideo()->SetVoodooThreaded(enabled);
}

bool emu_is_dynarec_enabled(void)
{
    return IsValidPointer(geardox) && geardox->GetI386()->IsDynarecEnabled();
}

void emu_set_native_resolution(bool enabled)
{
    if (IsValidPointer(geardox))
    {
        int native = emu_game_get_info().native_resolution;
        geardox->GetVideo()->EnableNativeResolution(native < 0 ? enabled : native != 0);
    }
}

void emu_apply_machine_settings(void)
{
    if (!IsValidPointer(geardox))
        return;

    GDOX_Machine_Settings settings;
    emu_game_config_to_settings(config_machine, &settings);

    if (!emu_game_is_open())
        emu_merge_state_machine(&settings);

    geardox->SetMachineSettings(settings);
    emu_game_apply_machine();
}

void emu_audio_mute(bool mute)
{
    audio_enabled = !mute;

    if (IsValidPointer(geardox))
        geardox->GetAudio()->Mute(mute);

    emu_audio_reset();
}

void emu_audio_update_levels(void)
{
    if (!IsValidPointer(geardox))
        return;

    Audio* audio = geardox->GetAudio();
    float levels[GDOX_AUDIO_LEVEL_COUNT];

    for (int i = 0; i < GDOX_AUDIO_LEVEL_COUNT; i++)
        levels[i] = emu_audio_get_mute(i) ? 0.0f : emu_audio_get_volume(i);

    audio->SetMasterVolume(levels[GDOX_AUDIO_LEVEL_MASTER]);
    audio->SetFMVolume(levels[GDOX_AUDIO_LEVEL_FM]);
    audio->SetPCMVolume(levels[GDOX_AUDIO_LEVEL_PCM]);
    audio->SetCDDAVolume(levels[GDOX_AUDIO_LEVEL_CDDA]);
    audio->SetBuzzerVolume(levels[GDOX_AUDIO_LEVEL_BUZZER]);
    audio->SetGUSVolume(levels[GDOX_AUDIO_LEVEL_GUS]);
    audio->SetDSSVolume(levels[GDOX_AUDIO_LEVEL_DSS]);
    audio->SetMT32Volume(levels[GDOX_AUDIO_LEVEL_MT32]);
    audio->SetGMVolume(levels[GDOX_AUDIO_LEVEL_GM]);
    audio->SetWavetableVolume(levels[GDOX_AUDIO_LEVEL_AWE32]);
}

float emu_audio_get_volume(int level)
{
    int game = emu_game_get_volume(level);
    return game >= 0 ? (float)game / 100.0f : config_audio.volumes[level];
}

bool emu_audio_get_mute(int level)
{
    int game = emu_game_get_mute(level);
    return game >= 0 ? (game == 1) : config_audio.mutes[level];
}

void emu_audio_reset(void)
{
    if (audio_enabled && sound_queue_is_open())
        sound_queue_flush();
    else
        emu_audio_restart();
}

void emu_audio_restart(void)
{
    if (!emu_host_audio_enabled)
        return;

    sound_queue_stop();

    if (audio_enabled)
        sound_queue_start(GDOX_AUDIO_SAMPLE_RATE, 2, GDOX_AUDIO_QUEUE_SIZE, config_audio.buffer_count);
}

bool emu_is_audio_open(void)
{
    return sound_queue_is_open();
}

bool emu_save_state_slot(int index)
{
    if (emu_is_empty())
        return false;

    std::string path = get_state_path(index);
    std::string directory = path.empty() ? get_savestates_dir() : path_directory(path);

    if (!MediaFile::MakeDirectories(directory.c_str()))
        return geardox->FailState("Unable to create the save state directory %s", directory.c_str());

    bool saved = path.empty() ? geardox->SaveState(directory.c_str(), index, true) :
        geardox->SaveState(path.c_str(), -1, true);

    if (index > 0)
        update_savestates_data();
    return saved;
}

static bool load_state(const char* path, int index, bool restart)
{
    if (!emu_floppy_flush())
        return geardox->FailState("Unable to save the floppy disk changes. The disks are still inserted.");

    if (!geardox->LoadState(path, index))
        return restart && restart_for_state(path, index);

    after_state_loaded(path, index);
    return true;
}

bool emu_load_state_slot(int index)
{
    if (emu_is_empty())
        return false;

    bool restart = index != 0;
    std::string path = get_state_path(index);
    const char* dir = path.empty() ? get_savestates_dir() : path.c_str();

    if (!path.empty())
        index = -1;

    if (!restart)
    {
        GDOX_SaveState_Header header = {};
        if (!geardox->GetSaveStateHeader(index, dir, &header))
            return false;
    }

    return load_state(dir, index, restart);
}

bool emu_save_state_file(const char* file_path)
{
    if (emu_is_empty())
        return false;

    return geardox->SaveState(file_path, -1, true);
}

bool emu_load_state_file(const char* file_path)
{
    if (emu_is_empty())
        return false;

    return load_state(file_path, -1, true);
}

void emu_merge_state_machine(GDOX_Machine_Settings* settings)
{
    const GDOX_Machine_Config& machine = state_machine;

    if (state_machine_content.empty() || (state_machine_content != emu_get_content_name(true)))
        return;

    settings->model = machine.model;
    settings->ram_mb = (int)(machine.ram_size / (1024 * 1024));
    settings->fpu = machine.fpu ? 1 : 0;
    settings->floppy_type[0] = machine.floppy_type[0];
    settings->floppy_type[1] = machine.floppy_type[1];
    settings->sound_card = machine.sound_card;
    settings->sound_irq = machine.sound_irq;
    settings->sound_dma = machine.sound_dma;
    settings->mpu = machine.mpu;
    settings->gus = machine.gus;
    settings->dss = machine.dss;
    settings->video_card = machine.video_card;
    settings->voodoo = machine.voodoo;
    settings->prefetch = machine.prefetch;
    settings->mouse = machine.mouse;
    settings->cdrom = machine.cdrom;
    settings->cdrom_speed = machine.cdrom_speed;
    settings->drive_timing = machine.drive_timing;
    settings->network_card = machine.network_card;
    settings->network_base = machine.network_base;
    settings->network_irq = machine.network_irq;
    settings->com_link[0] = machine.com_link[0];
    settings->com_link[1] = machine.com_link[1];
}

void emu_clear_state_machine(void)
{
    if (!state_pending)
        state_machine_content.clear();
}

static void apply_state_machine(void)
{
    if (emu_game_is_open())
        emu_game_refresh_settings();
    else
        emu_apply_machine_settings();
}

bool emu_load_pending_state(bool started)
{
    if (!state_pending)
        return false;

    state_pending = false;

    const char* path = state_pending_path.empty() ? NULL : state_pending_path.c_str();
    bool loaded = started && load_state(path, state_pending_index, false);
    state_pending_path.clear();
    state_pending_index = -1;

    if (!loaded)
    {
        state_machine_content.clear();
        apply_state_machine();

        if (!started)
        {
            const char* error = emu_game_get_error();
            geardox->FailState("%s", error[0] ? error : "Unable to restart the game to load the state");
        }
        else
            gui_notify(gui_NotificationError, NULL, "Unable to load the state", geardox->GetStateError());
    }
    else
        gui_notify(gui_NotificationInfo, ICON_MD_RESTORE, "Machine set as in the state", state_machine_differences.c_str());

    if (IsValidPointer(mcp_manager))
        mcp_manager->FinishStateLoad(loaded);

    return loaded;
}

bool emu_is_state_pending(void)
{
    return state_pending;
}

static bool restart_for_state(const char* path, int index)
{
    GDOX_Machine_Config machine;
    const char* differences = geardox->GetStateMachine(&machine);

    if (!IsValidPointer(differences))
        return false;

    Log("The state is for another machine, the PC restarts with it: %s", differences);
    state_machine = machine;
    state_machine_differences = differences;
    state_machine_content = emu_get_content_name(true);
    state_pending_path = IsValidPointer(path) ? path : "";
    state_pending_index = index;
    state_pending = true;
    apply_state_machine();

    gui_GameRestartResult result = gui_game_restart_if_needed();

    if (result == gui_GameRestartStarted)
        return true;

    if (result == gui_GameRestartFailed)
        return emu_load_pending_state(false);

    emu_reset();
    return emu_load_pending_state(true);
}

void emu_debug_state_restored(void)
{
    reset_mcp_audio();
    geardox->GetI386()->ResetDebuggerExecutionState();
    on_machine_changed();
}

void emu_input_state_restored(void)
{
    events_sync_input();
    geardox->ReleaseAllKeys();
}

void update_savestates_data(void)
{
    emu_savestates_generation++;

    for (int i = 0; i < 5; i++)
    {
        emu_savestates[i].magic = 0;
        emu_savestates[i].rom_name[0] = 0;
        SafeDeleteArray(emu_savestates_screenshots[i].data);
        emu_savestates_screenshots[i].width = 0;
        emu_savestates_screenshots[i].height = 0;
        emu_savestates_screenshots[i].size = 0;
    }

    if (emu_is_empty())
        return;

    for (int i = 0; i < 5; i++)
    {
        std::string path = get_state_path(i + 1);
        const char* dir = path.empty() ? get_savestates_dir() : path.c_str();
        int index = path.empty() ? i + 1 : -1;

        if (!geardox->GetSaveStateHeader(index, dir, &emu_savestates[i]))
            continue;

        if (emu_savestates[i].screenshot_size > 0)
        {
            emu_savestates_screenshots[i].data = new (std::nothrow) u8[emu_savestates[i].screenshot_size];

            if (!IsValidPointer(emu_savestates_screenshots[i].data))
                continue;

            emu_savestates_screenshots[i].size = emu_savestates[i].screenshot_size;

            if (!geardox->GetSaveStateScreenshot(index, dir, &emu_savestates_screenshots[i]))
            {
                SafeDeleteArray(emu_savestates_screenshots[i].data);
                emu_savestates_screenshots[i].size = 0;
            }
        }
    }
}

void emu_get_runtime(GDOX_Runtime_Info& runtime)
{
    memset(&runtime, 0, sizeof(runtime));

    if (IsValidPointer(geardox))
        geardox->GetRuntimeInfo(runtime);
    else
    {
        runtime.screen_width = GDOX_FRAME_BUFFER_WIDTH;
        runtime.screen_height = GDOX_FRAME_BUFFER_HEIGHT;
        runtime.display_width = GDOX_FRAME_BUFFER_WIDTH;
        runtime.display_height = GDOX_FRAME_BUFFER_HEIGHT;
        runtime.sample_rate = GDOX_AUDIO_SAMPLE_RATE;
    }
}

double emu_get_frame_rate(void)
{
    if (!IsValidPointer(geardox))
        return 60.0;

    GDOX_Runtime_Info runtime;
    emu_get_runtime(runtime);

    return runtime.frame_time > 0.0f ? 1000.0 / runtime.frame_time : 60.0;
}

void emu_get_info(char* info, int buffer_size)
{
    if (!IsValidPointer(info) || buffer_size <= 0)
        return;

    if (emu_is_empty())
    {
        strncpy_fit(info, "No media selected", (size_t)buffer_size);
        return;
    }

    Media* media = geardox->GetMedia();
    Firmware* firmware = geardox->GetFirmware();

    if (media->IsCDROM())
    {
        CdRomMedia* cdrom_media = geardox->GetCDROMMedia();
        GDOX_CdRomMSF length = cdrom_media->GetCdRomLength();
        snprintf(info, (size_t)buffer_size, "File Name: %s\nPath: %s\nCD-ROM Tracks: %d\nCD-ROM Length: %02d:%02d:%02d\n"
            "CRC: %08X\nFirmware Ready: %s", media->GetFileName(), media->GetFilePath(), cdrom_media->GetTrackCount(),
            length.minutes, length.seconds, length.frames, media->GetCRC(), firmware->IsReady() ? "Yes" : "No");
        return;
    }

    snprintf(info, (size_t)buffer_size, "File Name: %s\nPath: %s\nSize: %d bytes\nCRC: %08X\nFirmware Ready: %s",
        media->GetFileName(), media->GetFilePath(), media->GetSize(), media->GetCRC(),
        firmware->IsReady() ? "Yes" : "No");
}

GeardoxCore* emu_get_core(void)
{
    return geardox;
}

void emu_debug_step_over(void)
{
    if (!IsValidPointer(geardox))
        return;

    leave_breakpoint();
    emu_debug_step_frames_pending = 0;
    emu_debug_command = Debug_Command_StepOver;
    emu_debug_step_start = true;
    emu_resume();
}

void emu_debug_step_into(void)
{
    leave_breakpoint();
    emu_debug_step_frames_pending = 0;
    emu_debug_command = Debug_Command_Step;
    emu_debug_step_start = true;
    emu_resume();
}

bool emu_debug_step_out(void)
{
    if (!IsValidPointer(geardox))
        return false;

    leave_breakpoint();
    emu_debug_step_frames_pending = 0;
    bool call = geardox->GetI386()->AddStepOutBreakpoint();

    if (call)
        emu_debug_command = Debug_Command_Continue;
    else
    {
        emu_debug_command = Debug_Command_Step;
        emu_debug_step_start = true;
    }

    emu_resume();
    return call;
}

void emu_debug_step_frame(void)
{
    emu_debug_step_frames(1);
}

void emu_debug_step_frames(int frames)
{
    if (frames < 1)
        frames = 1;

    leave_breakpoint();
    emu_debug_step_frames_pending += frames;
    emu_debug_command = Debug_Command_StepFrame;
    emu_resume();
}

void emu_debug_break(void)
{
    emu_resume();
    emu_debug_step_frames_pending = 0;
    emu_debug_step_start = false;

    if (!IsValidPointer(geardox))
        return;

    geardox->GetI386()->ClearRunToBreakpoint();

    if (emu_debug_command == Debug_Command_None)
        return;

    emu_debug_command = Debug_Command_None;
    emu_debug_pc_changed = true;

    if (config_debug.dis_look_ahead_count > 0)
        geardox->GetI386()->DisassembleAhead(config_debug.dis_look_ahead_count);
}

void emu_debug_continue(void)
{
    leave_breakpoint();
    emu_debug_step_frames_pending = 0;
    emu_debug_command = Debug_Command_Continue;
    emu_resume();
}

void emu_debug_enable(void)
{
    if (config_debug.debug)
        return;

    config_debug.debug = true;
    emu_debug_command = Debug_Command_Continue;
    emu_debug_step_frames_pending = 0;

    if (IsValidPointer(geardox))
    {
        geardox->GetI386()->ClearRunToBreakpoint();
        geardox->GetI386()->ClearBreakpointHit();
    }

    if (emu_is_paused())
        emu_debug_break();
}

void emu_debug_cancel_step(void)
{
    emu_debug_step_frames_pending = 0;
    emu_debug_step_start = false;

    if (IsValidPointer(geardox))
        geardox->GetI386()->ClearRunToBreakpoint();

    if (emu_debug_command != Debug_Command_Continue)
        emu_debug_command = Debug_Command_None;
}

void emu_debug_override_start(bool paused)
{
    debug_start_override = true;
    debug_start_override_paused = paused;
}

void emu_debug_clear_start_override(void)
{
    debug_start_override = false;
}

bool emu_get_start_paused(void)
{
    return debug_start_override ? debug_start_override_paused : config_emulator.start_paused;
}

static void leave_breakpoint(void)
{
    if (IsValidPointer(geardox) && config_debug.debug && (emu_debug_command == Debug_Command_None))
    {
        GdbTarget::BreakpointScope breakpoints(gdb_target);
        geardox->GetI386()->SkipBreakpointAtPC();
    }
}

static void set_debug_start_state(void)
{
    bool paused = emu_get_start_paused();

    emu_debug_command = (config_debug.debug && !paused) ? Debug_Command_Continue : Debug_Command_None;
    emu_debug_step_frames_pending = 0;
}

void emu_update_joystick_type(void)
{
    if (!IsValidPointer(geardox))
        return;

    int type = emu_game_get_joystick() >= 0 ? emu_game_get_joystick() : config_input.joystick_type;
    geardox->GetInput()->SetJoystickType((type >= 0) && (type < GDOX_JOYSTICK_TYPE_COUNT) ?
        (GDOX_Joystick_Type)type : GDOX_JOYSTICK_NONE);
}

int emu_get_joystick_type(void)
{
    return IsValidPointer(geardox) ? (int)geardox->GetInput()->GetJoystickType() : (int)GDOX_JOYSTICK_NONE;
}

void emu_update_cga_output(void)
{
    if (!IsValidPointer(geardox))
        return;

    int output = emu_game_get_cga_output() >= 0 ? emu_game_get_cga_output() : config_video.cga_output;
    geardox->GetVideo()->SetCGAOutput(output);
}

bool emu_save_screenshot(const char* file_path)
{
    if (!IsValidPointer(file_path) || file_path[0] == '\0' || !IsValidPointer(emu_frame_buffer))
    {
        return false;
    }

    GDOX_Runtime_Info runtime;
    emu_get_runtime(runtime);
    const u8* rgba = emu_get_rgba_frame(runtime.screen_width, runtime.screen_height);
    int result = 0;

    if (IsValidPointer(rgba))
        result = stbi_write_png(file_path, runtime.screen_width, runtime.screen_height, 4, rgba, runtime.screen_width * 4);

    if (result != 0)
        Log("Screenshot saved to %s", file_path);
    else
        Error("Unable to save screenshot to %s", file_path);

    return result != 0;
}

static bool init_debug(void)
{
    size_t size = (size_t)EMU_DEBUG_FRAMEBUFFER_WIDTH * EMU_DEBUG_FRAMEBUFFER_HEIGHT * 4;
    emu_debug_framebuffer = new (std::nothrow) u8[size];

    if (!IsValidPointer(emu_debug_framebuffer))
        return false;

    memset(emu_debug_framebuffer, 0, size);
    emu_debug_voodoo = new (std::nothrow) u32[EMU_DEBUG_FRAMEBUFFER_WIDTH * EMU_DEBUG_FRAMEBUFFER_HEIGHT];
    emu_debug_voodoo_width = 0;
    emu_debug_voodoo_height = 0;
    emu_debug_voodoo_buffer = 0;
    return IsValidPointer(emu_debug_voodoo);
}

static void destroy_debug(void)
{
    SafeDeleteArray(emu_debug_framebuffer);
    SafeDeleteArray(emu_debug_voodoo);
}

static void update_debug_voodoo(void)
{
    emu_debug_voodoo_width = 0;
    emu_debug_voodoo_height = 0;

    if (!config_debug.debug || !config_debug.show_voodoo_buffers || emu_is_empty() || !geardox->GetVideo()->HasVoodoo())
        return;

    Voodoo* voodoo = geardox->GetVideo()->GetVoodoo();
    const Voodoo::Voodoo_Video* video = voodoo->GetVideo();
    const Voodoo::Voodoo_State* state = voodoo->GetState();
    u32 width = MIN(video->running ? video->width : voodoo->GetRowPixels(), (u32)EMU_DEBUG_FRAMEBUFFER_WIDTH);
    u32 height = MIN(video->running ? video->height : voodoo->GetBufferRows(), (u32)EMU_DEBUG_FRAMEBUFFER_HEIGHT);
    int buffer = config_debug.voodoo_buffer == 0 ? state->front_buffer : config_debug.voodoo_buffer == 1 ?
        state->back_buffer : voodoo->GetAuxBuffer();

    if ((width == 0) || (height == 0))
        return;

    voodoo->RenderBuffer(buffer, emu_debug_voodoo, width, height);
    emu_debug_voodoo_width = (int)width;
    emu_debug_voodoo_height = (int)height;
    emu_debug_voodoo_buffer = buffer;
}

static u32 debug_rgba(u32 color)
{
    return 0xFF000000U | ((color & 0xFF) << 16) | (color & 0xFF00) | ((color >> 16) & 0xFF);
}

// One row per pitch of CRTC addresses from address 0, in the rotation the CRTC uses now. The plane views are plain offsets
static void debug_buffer_info(int buffer, int pitch, Emu_Debug_Buffer_Info& info)
{
    Video* video = geardox->GetVideo();
    Video::Video_State* state = video->GetState();
    const u8* crtc = state->crtc;
    int row_scans = (crtc[k_video_cr_max_scan] & 0x1F) + 1;
    u32 addresses = 0x10000;

    if ((crtc[k_video_cr_underline] & 0x40) != 0)
        addresses = 0x4000;
    else if ((crtc[k_video_cr_mode] & 0x40) == 0)
        addresses = 0x8000;

    memset(&info, 0, sizeof(info));
    info.pitch = pitch > 0 ? pitch : crtc[k_video_cr_offset] * 2;

    if (info.pitch == 0)
        info.pitch = 80;

    info.cell_width = buffer == Emu_Debug_Buffer_256 ? 4 : 8;
    info.cell_height = buffer == Emu_Debug_Buffer_Text ? row_scans : 1;
    info.width = MIN(info.pitch * info.cell_width, EMU_DEBUG_FRAMEBUFFER_WIDTH);

    if (buffer <= Emu_Debug_Buffer_Plane3)
        addresses = VIDEO_PLANE_SIZE;

    info.height = MIN((int)(addresses / (u32)info.pitch) * info.cell_height, EMU_DEBUG_FRAMEBUFFER_HEIGHT);

    u32 start = video->GetStartAddress();
    int rows = (int)state->display_lines / (row_scans << ((crtc[k_video_cr_max_scan] >> 7) & 0x01));

    info.window_x = (int)(start % (u32)info.pitch) * info.cell_width;
    info.window_y = (int)(start / (u32)info.pitch) * info.cell_height;
    info.window_width = ((int)crtc[k_video_cr_horizontal_display] + 1) * info.cell_width;
    info.window_height = rows * info.cell_height;
}

static int debug_linear_auto_format(Video* video)
{
    if (!video->IsExtendedMode())
        return Emu_Debug_Linear_8;

    switch (video->GetExtendedFormat())
    {
        case Video::VIDEO_EXTENDED_555:
        case Video::VIDEO_EXTENDED_555_MIX:
            return Emu_Debug_Linear_15;
        case Video::VIDEO_EXTENDED_565:
            return Emu_Debug_Linear_16;
        case Video::VIDEO_EXTENDED_888:
            return Emu_Debug_Linear_24;
        default:
            return Emu_Debug_Linear_8;
    }
}

// Rows of pitch bytes from start, over all the installed video memory; start and pitch below zero or zero follow the mode
static void debug_linear_info(int pitch, int format, int start, Emu_Debug_Buffer_Info& info)
{
    static const int k_bytes[Emu_Debug_Linear_Count] = { 1, 1, 2, 2, 3 };

    Video* video = geardox->GetVideo();
    u32 size = video->GetVRAMSize();

    if (format == Emu_Debug_Linear_Auto)
        format = debug_linear_auto_format(video);

    int bytes = k_bytes[format];
    u32 current = video->GetStartAddress() * 4;

    if (pitch <= 0)
        pitch = (int)video->GetOffsetRegister() * 8;

    if (pitch <= 0)
        pitch = 1024;

    pitch = MAX(pitch, bytes);
    start = start < 0 ? (int)current : start;
    start = MIN(start, (int)size);

    memset(&info, 0, sizeof(info));
    info.format = format;
    info.bytes_per_pixel = bytes;
    info.start = (u32)start;
    info.pitch = pitch;
    info.cell_width = 1;
    info.cell_height = 1;
    info.width = MIN(pitch / bytes, EMU_DEBUG_FRAMEBUFFER_WIDTH);
    info.height = MIN((int)((size - (u32)start) / (u32)pitch), EMU_DEBUG_FRAMEBUFFER_HEIGHT);

    if (current >= (u32)start)
    {
        info.window_x = (int)((current - (u32)start) % (u32)pitch) / bytes;
        info.window_y = (int)((current - (u32)start) / (u32)pitch);
    }

    info.window_width = video->GetFrameWidth();
    info.window_height = video->GetFrameHeight();
}

static void debug_decode_linear(u32* pixels, const Emu_Debug_Buffer_Info& info)
{
    Video* video = geardox->GetVideo();
    const u8* vram = video->GetState()->vram;
    u32 bytes = (u32)info.bytes_per_pixel;

    for (int y = 0; y < info.height; y++)
    {
        u32* line = pixels + y * EMU_DEBUG_FRAMEBUFFER_WIDTH;
        const u8* source = vram + info.start + (u32)y * (u32)info.pitch;

        for (int x = 0; x < info.width; x++, source += bytes)
        {
            if (bytes == 1)
                line[x] = debug_rgba(video->GetDACColor(source[0]));
            else if (bytes == 3)
                line[x] = debug_rgba(((u32)source[2] << 16) | ((u32)source[1] << 8) | source[0]);
            else
            {
                u32 value = read_u16_le(source);
                bool is_565 = info.format == Emu_Debug_Linear_16;
                u32 red = is_565 ? (value >> 11) & 0x1F : (value >> 10) & 0x1F;
                u32 green = is_565 ? (value >> 5) & 0x3F : (value >> 5) & 0x1F;
                u32 blue = value & 0x1F;

                red = (red << 3) | (red >> 2);
                green = is_565 ? (green << 2) | (green >> 4) : (green << 3) | (green >> 2);
                blue = (blue << 3) | (blue >> 2);
                line[x] = debug_rgba((red << 16) | (green << 8) | blue);
            }
        }
    }
}

static void debug_decode_text(u32* pixels, const Emu_Debug_Buffer_Info& info)
{
    Video* video = geardox->GetVideo();
    Video::Video_State* state = video->GetState();
    u8 map = state->sequencer[k_video_sr_character_map];
    u32 font_a = ((map >> 2) & 0x03) * 0x4000 + ((map & 0x20) != 0 ? 0x2000 : 0);
    u32 font_b = (map & 0x03) * 0x4000 + ((map & 0x10) != 0 ? 0x2000 : 0);
    int columns = info.width / info.cell_width;
    int rows = info.height / info.cell_height;

    for (int row = 0; row < rows; row++)
    {
        for (int column = 0; column < columns; column++)
        {
            u32 offset = video->GetCRTCOffset((u32)row * (u32)info.pitch + (u32)column, 0);
            u8 character = video->PeekPlane(0, offset);
            u8 attribute = video->PeekPlane(1, offset);
            u32 foreground = debug_rgba(video->GetAttributeColor(attribute & 0x0F));
            u32 background = debug_rgba(video->GetAttributeColor(attribute >> 4));
            u32 font = ((attribute & 0x08) != 0 ? font_a : font_b) + (u32)character * 32;

            for (int y = 0; y < info.cell_height; y++)
            {
                u8 bits = video->PeekPlane(2, font + (u32)y);
                u32* line = pixels + (row * info.cell_height + y) * EMU_DEBUG_FRAMEBUFFER_WIDTH + column * 8;

                for (int x = 0; x < 8; x++)
                    line[x] = ((bits >> (7 - x)) & 0x01) != 0 ? foreground : background;
            }
        }
    }
}

u32 emu_debug_get_6845_offset(const Emu_Debug_Buffer_Info& info, int x, int y)
{
    u32 column = (u32)x >> 3;

    if (info.cell_height > 1)
        return ((u32)(y / info.cell_height) * (u32)info.pitch + column) * 2;

    if (geardox->GetVideo()->IsCGA())
        return (((u32)y & 0x01) << 13) + ((u32)y >> 1) * (u32)info.pitch + column;

    u32 page_lines = (u32)info.height / 2;
    u32 line = (u32)y % page_lines;
    return ((u32)y / page_lines) * 0x8000 + (line & 0x03) * 0x2000 + (line >> 2) * (u32)info.pitch + column;
}

static void debug_decode_hercules(u32* pixels, Emu_Debug_Buffer_Info& info)
{
    Video* video = geardox->GetVideo();
    Video::Video_State* state = video->GetState();
    int columns = MAX((int)video->GetMC6845()->GetHorizontalDisplayed(), 1);
    bool graphics = video->IsHerculesGraphics();
    int stride = graphics ? columns * 2 : columns;
    int page_lines = MIN(0x2000 / stride * 4, EMU_DEBUG_FRAMEBUFFER_HEIGHT / 2);

    memset(&info, 0, sizeof(info));
    info.cell_width = 8;
    info.cell_height = graphics ? 1 : 14;
    info.pitch = stride;
    info.width = MIN(stride * 8, EMU_DEBUG_FRAMEBUFFER_WIDTH);
    info.height = graphics ? page_lines * 2 : MIN(0x1000 / (columns * 2), EMU_DEBUG_FRAMEBUFFER_HEIGHT / 14) * 14;
    info.window_y = graphics && (state->hercules_mode & 0x80) != 0 ? page_lines : 0;
    info.window_width = info.width;
    info.window_height = (int)state->display_lines;

    for (int y = 0; y < info.height; y++)
    {
        u32* line = pixels + y * EMU_DEBUG_FRAMEBUFFER_WIDTH;

        for (int x = 0; x < info.width; x++)
        {
            u32 offset = emu_debug_get_6845_offset(info, x, y);
            u8 data = state->vram[offset];
            u8 attribute = graphics ? 0x0F : state->vram[offset + 1];
            u8 bits = graphics ? data : k_osd_font_14[data * 14 + y % 14];
            bool reverse = (attribute & 0x77) == 0x70;
            bool lit = ((bits >> (7 - (x & 0x07))) & 0x01) != 0;

            line[x] = debug_rgba(Video::GetHerculesColor(lit != reverse ? 2 + ((attribute >> 3) & 0x01) : 0));
        }
    }
}

static void debug_decode_cga(u32* pixels, Emu_Debug_Buffer_Info& info)
{
    Video* video = geardox->GetVideo();
    Video::Video_State* state = video->GetState();
    MC6845* crtc = video->GetMC6845();
    const u8* vram = video->GetVRAM();
    u8 mode = state->cga_mode;
    u8 color = state->cga_color;
    int columns = MAX((int)crtc->GetHorizontalDisplayed(), 1);

    memset(&info, 0, sizeof(info));
    info.cell_width = 8;
    info.cell_height = (mode & 0x02) != 0 ? 1 : 8;
    info.pitch = columns;

    if ((mode & 0x02) == 0)
    {
        int rows = MIN(VIDEO_CGA_VRAM_SIZE / (columns * 2), EMU_DEBUG_FRAMEBUFFER_HEIGHT / 8);
        info.width = MIN(columns * 8, EMU_DEBUG_FRAMEBUFFER_WIDTH);
        info.height = rows * 8;

        for (int row = 0; row < rows; row++)
        {
            for (int column = 0; column < info.width / 8; column++)
            {
                u32 offset = ((u32)(row * columns + column) * 2) & (VIDEO_CGA_VRAM_SIZE - 1);
                u8 attribute = vram[offset + 1];
                u32 foreground = debug_rgba(video->GetCGAColor(attribute & 0x0F));
                u32 background = debug_rgba(video->GetCGAColor((attribute >> 4) & ((mode & 0x20) != 0 ? 0x07 : 0x0F)));

                for (int y = 0; y < 8; y++)
                {
                    u8 bits = k_osd_font_8[vram[offset] * 8 + y];
                    u32* line = pixels + (row * 8 + y) * EMU_DEBUG_FRAMEBUFFER_WIDTH + column * 8;

                    for (int x = 0; x < 8; x++)
                        line[x] = ((bits >> (7 - x)) & 0x01) != 0 ? foreground : background;
                }
            }
        }
    }
    else
    {
        bool high = (mode & 0x10) != 0;
        u32 palette[4];
        u32 intensity = (color & 0x10) != 0 ? 0x08 : 0x00;
        u32 base = (mode & 0x04) != 0 ? 0x03 : ((color & 0x20) != 0 ? 0x03 : 0x02);

        palette[0] = debug_rgba(video->GetCGAColor(high ? 0 : color & 0x0F));
        palette[1] = debug_rgba(video->GetCGAColor(high ? color & 0x0F : base | intensity));
        palette[2] = debug_rgba(video->GetCGAColor(((mode & 0x04) != 0 ? 0x04 : base + 2) | intensity));
        palette[3] = debug_rgba(video->GetCGAColor(((mode & 0x04) != 0 ? 0x07 : base + 4) | intensity));
        info.pitch = 80;
        info.width = 640;
        info.height = 200;
        info.window_width = 640;
        info.window_height = 200;

        for (int y = 0; y < 200; y++)
        {
            const u8* source = vram + ((y & 0x01) << 13) + (y >> 1) * 80;
            u32* line = pixels + y * EMU_DEBUG_FRAMEBUFFER_WIDTH;

            for (int x = 0; x < 640; x++)
            {
                u8 data = source[x >> 3];
                line[x] = high ? palette[(data >> (7 - (x & 0x07))) & 0x01] :
                    palette[(data >> (6 - ((x >> 1) & 0x03) * 2)) & 0x03];
            }
        }

        return;
    }

    info.window_width = columns * 8;
    info.window_height = (int)state->display_lines;
}

void emu_debug_decode_buffer(int buffer, int pitch, int format, int start, u8* output, Emu_Debug_Buffer_Info& info)
{
    u32* pixels = (u32*)output;

    if (geardox->GetVideo()->IsCGA())
    {
        debug_decode_cga(pixels, info);
        return;
    }

    if (geardox->GetVideo()->IsHercules())
    {
        debug_decode_hercules(pixels, info);
        return;
    }

    if (buffer == Emu_Debug_Buffer_Linear)
    {
        debug_linear_info(pitch, format, start, info);
        debug_decode_linear(pixels, info);
        return;
    }

    debug_buffer_info(buffer, pitch, info);

    if (buffer == Emu_Debug_Buffer_Text)
    {
        debug_decode_text(pixels, info);
        return;
    }

    Video* video = geardox->GetVideo();
    int columns = info.width / info.cell_width;

    for (int y = 0; y < info.height; y++)
    {
        u32* line = pixels + y * EMU_DEBUG_FRAMEBUFFER_WIDTH;

        for (int column = 0; column < columns; column++)
        {
            u32 address = (u32)y * (u32)info.pitch + (u32)column;
            u32 offset = buffer <= Emu_Debug_Buffer_Plane3 ? address & 0xFFFF : video->GetCRTCOffset(address, 0);
            u8 planes[VIDEO_PLANE_COUNT];

            for (int plane = 0; plane < VIDEO_PLANE_COUNT; plane++)
                planes[plane] = video->PeekPlane(plane, offset);

            if (buffer == Emu_Debug_Buffer_256)
            {
                for (int x = 0; x < 4; x++)
                    line[column * 4 + x] = debug_rgba(video->GetDACColor(planes[x]));
            }
            else if (buffer == Emu_Debug_Buffer_Planar)
            {
                for (int x = 0; x < 8; x++)
                {
                    int bit = 7 - x;
                    int value = ((planes[0] >> bit) & 1) | (((planes[1] >> bit) & 1) << 1) |
                        (((planes[2] >> bit) & 1) << 2) | (((planes[3] >> bit) & 1) << 3);
                    line[column * 8 + x] = debug_rgba(video->GetAttributeColor(value));
                }
            }
            else
            {
                for (int x = 0; x < 8; x++)
                    line[column * 8 + x] = ((planes[buffer] >> (7 - x)) & 0x01) != 0 ? 0xFFFFFFFFU : 0xFF000000U;
            }
        }
    }
}

void emu_debug_update(void)
{
    static u64 last_key = 0;

    update_debug_voodoo();

    if (!config_debug.show_vram_viewer || emu_is_empty())
    {
        last_key = 0;
        return;
    }

    u64 key = geardox->GetMemory()->GetDebugSnapshotId() * 1099511628211ULL;
    key = (key ^ geardox->GetScheduler()->GetClocks()) * 1099511628211ULL;
    key = (key ^ (u64)config_debug.vram_viewer_tab) * 1099511628211ULL;
    key = (key ^ (u64)config_debug.vram_viewer_pitch) * 1099511628211ULL;
    key = (key ^ (u64)config_debug.vram_viewer_linear_format) * 1099511628211ULL;
    key = (key ^ (u64)config_debug.vram_viewer_linear_pitch) * 1099511628211ULL;
    key = (key ^ (u64)(config_debug.vram_viewer_linear_auto_start ? -1 : config_debug.vram_viewer_linear_start)) *
        1099511628211ULL;

    if (key == last_key)
        return;

    last_key = key;
    emu_debug_decode_buffer(config_debug.vram_viewer_tab, config_debug.vram_viewer_tab == Emu_Debug_Buffer_Linear ?
        config_debug.vram_viewer_linear_pitch : config_debug.vram_viewer_pitch, config_debug.vram_viewer_linear_format,
        config_debug.vram_viewer_linear_auto_start ? -1 : config_debug.vram_viewer_linear_start, emu_debug_framebuffer,
        emu_debug_framebuffer_info);
}

int emu_get_debug_buffer_png(int buffer, int pitch, int format, int start, unsigned char** out_buffer,
    Emu_Debug_Buffer_Info& info)
{
    if (!IsValidPointer(out_buffer) || emu_is_empty())
        return 0;

    *out_buffer = NULL;

    u8* pixels = new (std::nothrow) u8[(size_t)EMU_DEBUG_FRAMEBUFFER_WIDTH * EMU_DEBUG_FRAMEBUFFER_HEIGHT * 4];

    if (!IsValidPointer(pixels))
        return 0;

    emu_debug_decode_buffer(buffer, pitch, format, start, pixels, info);

    int size = 0;
    *out_buffer = stbi_write_png_to_mem(pixels, EMU_DEBUG_FRAMEBUFFER_WIDTH * 4, info.width, info.height, 4, &size);
    SafeDeleteArray(pixels);
    return size;
}

int emu_get_voodoo_buffer_png(int buffer, unsigned char** out_buffer, int* width, int* height)
{
    if (!IsValidPointer(out_buffer) || emu_is_empty() || !geardox->GetVideo()->HasVoodoo())
        return 0;

    *out_buffer = NULL;
    Voodoo* voodoo = geardox->GetVideo()->GetVoodoo();
    const Voodoo::Voodoo_Video* video = voodoo->GetVideo();
    u32 w = video->running ? video->width : voodoo->GetRowPixels();
    u32 h = video->running ? video->height : voodoo->GetBufferRows();

    if ((w == 0) || (h == 0))
        return 0;

    u32* pixels = new u32[w * h];
    voodoo->RenderBuffer(buffer, pixels, w, h);

    for (u32 i = 0; i < w * h; i++)
    {
        u32 c = pixels[i];
        pixels[i] = 0xFF000000 | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
    }

    int size = 0;
    *out_buffer = stbi_write_png_to_mem((const unsigned char*)pixels, (int)w * 4, (int)w, (int)h, 4, &size);
    SafeDeleteArray(pixels);
    *width = (int)w;
    *height = (int)h;
    return size;
}

int emu_get_screenshot_png(unsigned char** out_buffer)
{
    if (!IsValidPointer(out_buffer) || !IsValidPointer(emu_frame_buffer))
        return 0;

    *out_buffer = NULL;
    GDOX_Runtime_Info runtime;
    emu_get_runtime(runtime);
    const u8* rgba = emu_get_rgba_frame(runtime.screen_width, runtime.screen_height);

    if (!IsValidPointer(rgba))
        return 0;

    int size = 0;
    *out_buffer = stbi_write_png_to_mem(rgba, runtime.screen_width * 4, runtime.screen_width,
        runtime.screen_height, 4, &size);
    return size;
}

bool emu_start_vgm_recording(const char* file_path)
{
    if (emu_is_empty())
        return false;

    if (geardox->GetAudio()->IsVgmRecording())
        emu_stop_vgm_recording();

    char game_name[GDOX_MAX_PATH];
    get_filename_without_extension(geardox->GetMedia()->GetFileName(), game_name, sizeof(game_name));

    GDOX_VGM_Metadata metadata;
    metadata.game_name = game_name;
    metadata.system_name = "IBM PC/AT";
    metadata.comment = "Created with " GDOX_TITLE " " GDOX_VERSION;

    if (!geardox->GetAudio()->StartVgmRecording(file_path, GDOX_SOUND_CLOCK_RATE, metadata))
        return false;

    Log("VGM recording started: %s", file_path);
    return true;
}

void emu_stop_vgm_recording(void)
{
    if (geardox->GetAudio()->IsVgmRecording())
    {
        geardox->GetAudio()->StopVgmRecording();
        Log("VGM recording stopped");
    }
}

bool emu_is_vgm_recording(void)
{
    return geardox->GetAudio()->IsVgmRecording();
}

bool emu_start_video_recording(const char* file_path)
{
    if (emu_is_empty())
        return false;

    if (video_recorder_is_recording() && !emu_stop_video_recording())
        return false;

    GDOX_Runtime_Info runtime;
    emu_get_runtime(runtime);

    int width = 0;
    int height = 0;
    video_recording_output = ogl_renderer_get_output_size(&width, &height) && (width > 1) && (height > 1);
    emu_video_recording_frame_pending = false;

    if (video_recording_output)
    {
        width &= ~1;
        height &= ~1;
    }
    else
        get_video_recording_size(runtime, &width, &height);

    if (!video_recorder_start(file_path, width, height, emu_get_frame_rate(), GDOX_AUDIO_SAMPLE_RATE,
        (Video_Recorder_Quality)config_video.recording_quality))
        return false;

    Log("Video recording started: %s (%dx%d%s)", file_path, width, height, video_recording_output ? ", shader output" : "");
    return true;
}

bool emu_stop_video_recording(void)
{
    if (!video_recorder_is_recording())
        return false;

    ogl_renderer_flush_recording();
    if (!video_recorder_stop())
        return false;

    Log("Video recording stopped");
    return true;
}

bool emu_is_video_recording(void)
{
    return video_recorder_is_recording();
}

static void get_video_recording_size(const GDOX_Runtime_Info& runtime, int* width, int* height)
{
    int selected_ratio = emu_game_get_aspect_ratio();
    float ratio = 0.0f;

    if (config_video.recording_ratio > 0)
        selected_ratio = config_video.recording_ratio - 1;

    switch (selected_ratio)
    {
        case 1:
            ratio = 4.0f / 3.0f;
            break;
        case 2:
            ratio = 16.0f / 9.0f;
            break;
        case 3:
            ratio = 16.0f / 10.0f;
            break;
        case 4:
            ratio = 6.0f / 5.0f;
            break;
        default:
            ratio = (float)runtime.display_width / (float)runtime.display_height;
    }

    int base_width = runtime.display_width;
    int base_height = runtime.display_height;

    if (runtime.display_width * runtime.screen_height == runtime.display_height * runtime.screen_width)
    {
        base_width = runtime.screen_width;
        base_height = runtime.screen_height;
    }

    if ((float)base_width > (float)base_height * ratio)
        base_height = (int)roundf((float)base_width / ratio);
    else
        base_width = (int)roundf((float)base_height * ratio);

    *width = base_width * config_video.recording_scale;
    *height = base_height * config_video.recording_scale;
    *width += *width & 1;
    *height += *height & 1;
}

void emu_mcp_set_transport(int mode, int tcp_port, const char* tcp_address)
{
    if (IsValidPointer(mcp_manager))
        mcp_manager->SetTransportMode((McpTransportMode)mode, tcp_port, tcp_address);
}

void emu_mcp_start(void)
{
    if (IsValidPointer(mcp_manager))
        mcp_manager->Start();
}

void emu_mcp_stop(void)
{
    if (IsValidPointer(mcp_manager))
        mcp_manager->Stop();
}

bool emu_mcp_is_running(void)
{
    return IsValidPointer(mcp_manager) && mcp_manager->IsRunning();
}

int emu_mcp_get_transport_mode(void)
{
    return IsValidPointer(mcp_manager) ? mcp_manager->GetTransportMode() : 0;
}

const char* emu_mcp_get_http_address(void)
{
    return IsValidPointer(mcp_manager) ? mcp_manager->GetTcpAddress() : "127.0.0.1";
}

int emu_mcp_get_http_port(void)
{
    return IsValidPointer(mcp_manager) ? mcp_manager->GetTcpPort() : 7777;
}

bool emu_gdb_start(int port, bool wait)
{
    if (!IsValidPointer(gdb_server))
        return false;

    gdb_target->SetWaitProgram(wait);

    if (!gdb_server->Start(port))
        return false;

    config_debug.debug = true;
    return true;
}

void emu_gdb_stop(void)
{
    if (IsValidPointer(gdb_server))
        gdb_server->Stop();

    if (IsValidPointer(gdb_target))
        gdb_target->Detach();
}

bool emu_gdb_is_running(void)
{
    return IsValidPointer(gdb_server) && gdb_server->IsRunning();
}

bool emu_gdb_is_connected(void)
{
    return IsValidPointer(gdb_server) && gdb_server->IsConnected();
}

int emu_gdb_get_port(void)
{
    return IsValidPointer(gdb_server) && gdb_server->IsRunning() ? gdb_server->GetPort() : config_debug.gdb_port;
}

static void gdb_program_event(void* context, u8 type)
{
    static_cast<GdbTarget*>(context)->OnProgramEvent(type);
}

void emu_mcp_pump_commands(void)
{
    if (IsValidPointer(mcp_manager))
        mcp_manager->PumpCommands();
}

void emu_reset_rewind_timing(void)
{
    reset_rewind_timing();
}

static void load_media_thread_func(void)
{
    if (loading_request_type == Loading_Request_Game)
    {
        emu_game_prepare_thread();
        loading_result = true;
        loading_state.store(Loading_State_Finished);
        return;
    }

    if (loading_request_type == Loading_Request_Task)
    {
        loading_task();
        loading_result = true;
        loading_state.store(Loading_State_Finished);
        return;
    }

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    if (loading_request_type == Loading_Request_PhysicalCdRom)
        loading_result = geardox->LoadPhysicalCdRom(loading_file_path);
    else
#endif
        loading_result = geardox->LoadMedia(loading_file_path, loading_cdrom_label.c_str());

    loading_state.store(Loading_State_Finished);
}

static void reset_mcp_audio(void)
{
    if (emu_mcp_is_running())
        mcp_manager->GetAudio().Reset();
}

static void reset_buffers(void)
{
    reset_mcp_audio();

    size_t frame_buffer_size = (size_t)GDOX_MAX_FRAME_BUFFER_WIDTH * GDOX_MAX_FRAME_BUFFER_HEIGHT * 4;
    memset(emu_frame_buffer, 0, frame_buffer_size);
    memset(audio_buffer, 0, GDOX_AUDIO_BUFFER_SIZE * sizeof(s16));
    emu_frame_stale = false;
}

const u8* emu_get_rgba_frame(int width, int height)
{
    if (!IsValidPointer(rgba_frame_buffer))
        rgba_frame_buffer = new (std::nothrow) u8[(size_t)GDOX_MAX_FRAME_BUFFER_WIDTH * GDOX_MAX_FRAME_BUFFER_HEIGHT * 4];

    if (!IsValidPointer(rgba_frame_buffer))
        return NULL;

    const u32* source = (const u32*)emu_frame_buffer;
    u8* destination = rgba_frame_buffer;
    int pixels = width * height;

    for (int i = 0; i < pixels; i++, destination += 4)
    {
        u32 color = source[i];
        destination[0] = (u8)(color >> 16);
        destination[1] = (u8)(color >> 8);
        destination[2] = (u8)color;
        destination[3] = 0xFF;
    }

    return rgba_frame_buffer;
}

static void on_machine_changed(void)
{
    emu_dev_sync_state();
    if (IsValidPointer(gdb_target))
        gdb_target->OnStateRestored();

    emu_debug_command = Debug_Command_None;
    emu_debug_step_frames_pending = 0;
    emu_debug_pc_changed = true;
    emu_machine_generation++;
    input_macro_stop();

    if (IsValidPointer(mcp_manager))
        mcp_manager->ReleasePendingButtons();
}

static void reset_run_state(void)
{
    on_machine_changed();
    emu_frame_counter = 0;
    reset_buffers();
    emu_audio_reset();
    rewind_reset();
    runahead_reset();
}

static const char* get_savestates_dir(void)
{
    switch ((Directory_Location)config_emulator.savestates_dir_option)
    {
        default:
        case Directory_Location_Default:
            return config_default_save_states_path;
        case Directory_Location_ROM:
            return !emu_game_is_open() && is_physical_cdrom() ? config_default_save_states_path : NULL;
        case Directory_Location_Custom:
            return config_emulator.savestates_path.c_str();
    }
}

static bool unload_media(void)
{
    if (loading_state.load() != Loading_State_None)
        return false;

    if (!geardox->GetMedia()->IsReady())
        return false;

    gui_debug_trace_logger_reset("media_change");
    reset_buffers();
    emu_audio_reset();
    geardox->EjectMedia();
    rewind_reset();
    update_savestates_data();
    return true;
}

static void after_state_loaded(const char* path, int index)
{
    if (!emu_game_is_open())
        config_machine.turbo = geardox->IsTurbo();

    restore_state_frame(path, index);
    emu_floppy_reconcile();
    emu_hard_disk_state_loaded(false);
    emu_debug_state_restored();
    emu_input_state_restored();
    rewind_reset();
    emu_midi_state_loaded();
    emu_net_state_loaded();
}

static void restore_state_frame(const char* path, int index)
{
    GDOX_Runtime_Info runtime;
    emu_get_runtime(runtime);
    GDOX_SaveState_Screenshot screenshot;
    screenshot.width = 0;
    screenshot.height = 0;
    screenshot.size = GDOX_MAX_FRAME_BUFFER_WIDTH * GDOX_MAX_FRAME_BUFFER_HEIGHT * 4;
    screenshot.data = new (std::nothrow) u8[screenshot.size];

    emu_frame_stale = !IsValidPointer(screenshot.data) || !geardox->GetSaveStateScreenshot(index, path, &screenshot) ||
        ((int)screenshot.width != runtime.screen_width) || ((int)screenshot.height != runtime.screen_height);

    if (!emu_frame_stale)
        memcpy(emu_frame_buffer, screenshot.data, screenshot.size);

    SafeDeleteArray(screenshot.data);
}

static std::string get_state_path(int index)
{
    if (!emu_game_is_open() && is_physical_cdrom())
        return "";

    std::string directory = emu_game_get_disk()->GetOutputDirectory("save_states_dir");

    if (directory.empty())
    {
        const char* configured = get_savestates_dir();
        directory = IsValidPointer(configured) ? configured : emu_get_content_folder();

        if (directory.empty())
            directory = config_default_save_states_path;
    }

    std::string name = emu_get_content_name(true);
    return path_join(directory, (name.empty() ? "PC" : name) + ".state" + int_to_string(index));
}

static bool is_physical_cdrom(void)
{
#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
    return geardox->GetMedia()->IsPhysicalCdRom();
#else
    return false;
#endif
}

static std::string get_content_path(void)
{
    if (geardox->GetMedia()->IsReady())
        return is_physical_cdrom() ? std::string() : std::string(geardox->GetMedia()->GetFilePath());

    if (emu_floppy_get_content_path()[0] != 0)
        return emu_floppy_get_content_path();

    return emu_hard_disk_get_content_path();
}

std::string emu_get_content_folder(void)
{
    if (emu_game_is_open())
        return emu_game_get_disk()->GetFolder();

    std::string content = get_content_path();
    return content.empty() ? std::string() : path_directory(trim_trailing_separators(content));
}

std::string emu_get_content_name(bool unique)
{
    if (emu_game_is_open())
        return unique ? path_filename(emu_game_get_disk()->GetFolder()) : safe_file_name(emu_game_get_name(), "Geardox");

    std::string content = get_content_path();
    return content.empty() ? std::string() : path_strip_extension(path_filename(trim_trailing_separators(content)));
}

static void update_key_map(void)
{
    std::string title;
    std::string path = get_key_map_path(&title);
    std::string global_path = get_global_key_map_path();
    const char* game_keys = emu_game_get_keys();
    KeyMap* key_map = geardox->GetKeyMap();
    KeyMapper* mapper = geardox->GetKeyMapper();
    std::string error;

    mapper->SetTitle(title.c_str());

    if ((path == key_map_path) && (global_path == global_key_map_path) && (key_map_game_keys == game_keys))
        return;

    save_key_map();

    if (global_path != global_key_map_path)
    {
        global_key_map_path = global_path;

        if (!key_map->LoadGlobalFile(global_path.c_str(), &error))
        {
            Log("Ignoring the key map %s: %s", global_path.c_str(), error.c_str());
            gui_notify(gui_NotificationError, ICON_MD_KEYBOARD, "Key map ignored", error.c_str(), "key_map");
        }
    }

    if (path == key_map_path)
    {
        if (key_map_game_keys != game_keys)
        {
            key_map_game_keys = game_keys;

            if (!key_map->SetLayer(GDOX_KEY_MAP_GAME, game_keys, &error))
                key_map->ClearLayer(GDOX_KEY_MAP_GAME);
        }

        return;
    }

    mapper->Close();
    key_map_path = path;
    key_map_game_keys = game_keys;

    if (!key_map->LoadFiles(path.c_str(), game_keys, &error))
    {
        Log("Ignoring the key map %s: %s", path.c_str(), error.c_str());
        gui_notify(gui_NotificationError, ICON_MD_KEYBOARD, "Key map ignored", error.c_str(), "key_map");
    }
}

static std::string get_key_map_path(std::string* title)
{
    if (emu_game_is_open())
    {
        *title = emu_game_get_name();
        return emu_game_get_key_map_path();
    }

    const char* content = geardox->GetMedia()->IsReady() ? geardox->GetMedia()->GetFilePath() : "";

    if (content[0] == '\0')
        content = emu_floppy_get_content_path();

    if (content[0] == '\0')
        content = emu_hard_disk_get_content_path();

    *title = content[0] != '\0' ? get_filename(content) : "";

    if (content[0] == '\0')
        return "";

    std::string directory = emu_get_save_folder(Save_Folder_Key_Maps, NULL);
    char name[GDOX_MAX_PATH];
    char path[GDOX_MAX_PATH];

    get_filename_without_extension(content, name, sizeof(name));
    join_path(directory.c_str(), (std::string(name) + ".keys").c_str(), path, sizeof(path));

    std::string global = get_global_key_map_path();

    if ((global.size() == strlen(path)) && ends_with_no_case(path, global.c_str()))
    {
        *title = "";
        return "";
    }

    return path;
}

static std::string get_global_key_map_path(void)
{
    char path[GDOX_MAX_PATH];

    join_path(emu_get_save_folder(Save_Folder_Key_Maps, NULL).c_str(), "PC.keys", path, sizeof(path));
    return path;
}

static void save_key_map(void)
{
    KeyMap* key_map = geardox->GetKeyMap();
    const std::string* paths[2] = { &key_map_path, &global_key_map_path };
    const GDOX_Key_Map_Layer layers[2] = { GDOX_KEY_MAP_USER, GDOX_KEY_MAP_GLOBAL };

    for (int i = 0; i < 2; i++)
    {
        if (key_map->IsChanged(layers[i]) && !key_map->IsLayerEmpty(layers[i]) && !paths[i]->empty())
            MediaFile::MakeDirectories(path_directory(*paths[i]).c_str());

        if (key_map->SaveFile(layers[i], paths[i]->c_str()))
            continue;

        Log("Unable to save the key map %s", paths[i]->c_str());
        gui_notify(gui_NotificationError, ICON_MD_KEYBOARD, "Unable to save the key map", paths[i]->c_str(), "key_map");
    }
}

static bool get_cmos_path(int model, char* path, size_t path_size)
{
    char file_name[GDOX_MAX_PATH];

    snprintf(file_name, sizeof(file_name), "%s.cmos", k_machine_profiles[model].key);
    return join_path(emu_get_save_folder(Save_Folder_CMOS, NULL).c_str(), file_name, path, path_size);
}

static void load_cmos(int model)
{
    char path[GDOX_MAX_PATH];
    cmos_model = model;
    bool has_path = get_cmos_path(model, path, sizeof(path));
    GDOX_CMOS_File_Result result = geardox->LoadCMOSFile(has_path ? path : NULL);

    if (result == GDOX_CMOS_FILE_INVALID)
        Error("Invalid CMOS file: %s", path);
    else if (result == GDOX_CMOS_FILE_LOADED)
        Log("CMOS loaded from %s", path);
}

static void save_cmos(void)
{
    char path[GDOX_MAX_PATH];

    if ((cmos_model < 0) || !get_cmos_path(cmos_model, path, sizeof(path)))
        return;

    MediaFile::MakeDirectories(path_directory(path).c_str());
    GDOX_CMOS_File_Result result = geardox->SaveCMOSFileIfChanged(path);

    if (result == GDOX_CMOS_FILE_FAILED)
        Error("Unable to save CMOS: %s", path);
    else if (result == GDOX_CMOS_FILE_SAVED)
        Log("CMOS saved to %s", path);
}

static void notify_machine(bool starting_game)
{
    const GDOX_Machine_Config& config = geardox->GetMachineConfig();
    const GDOX_Machine_Report& report = geardox->GetMachineReport();

    if (!IsValidPointer(report.title) && (report.warning_count == 0))
        return;

    char message[256];
    std::string detail;

    get_machine_headline(config, report, message, sizeof(message));
    Log("%s", message);

    for (int i = 0; i < report.warning_count; i++)
    {
        Log("%s", report.warnings[i]);
        detail += (i > 0 ? "\n" : "");
        detail += report.warnings[i];
    }

    if (report.warning_count > 0)
        gui_notify(gui_NotificationWarning, ICON_MD_MEMORY, starting_game ? "Machine settings" : message, detail.c_str());
    else if (!starting_game)
        gui_notify(gui_NotificationInfo, ICON_MD_MEMORY, message, NULL, "machine");
}

static void notify_turbo(void)
{
    if (geardox->IsPoweredOn() && !geardox->IsTurbo())
        gui_notify(gui_NotificationInfo, ICON_MD_SPEED, "Turbo off", NULL, "turbo");
}

static void sync_cmos(void)
{
    int model = geardox->GetPendingMachineConfig().model;

    save_cmos();

    if (model != cmos_model)
        load_cmos(model);
}

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
static void stop_physical_cdrom_after_error(void)
{
    char device_id[256];
    strncpy_fit(device_id, geardox->GetMedia()->GetPhysicalCdRomDeviceId(), sizeof(device_id));

    if (!unload_media())
        return;

    Error("Physical CD-ROM media error on %s, disc ejected", device_id);
}
#endif

static void reset_rewind_timing(void)
{
    rewind_last_counter = 0;
}

static double get_rewind_pop_seconds(void)
{
    Uint64 now = SDL_GetPerformanceCounter();

    if (rewind_last_counter == 0)
    {
        rewind_last_counter = now;
        return 0.0;
    }

    double elapsed = (double)(now - rewind_last_counter) / (double)SDL_GetPerformanceFrequency();
    rewind_last_counter = now;

    if (elapsed < 0.0)
        elapsed = 0.0;
    else if (elapsed > 0.25)
        elapsed = 0.25;

    return elapsed * (double)config_rewind.speed;
}
