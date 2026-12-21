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

#ifndef CONFIG_DATA_H
#define CONFIG_DATA_H

#include <SDL3/SDL.h>
#include <string>
#include "geardox.h"

static const int config_version = 2;
static const int config_minimum_version = 1;
static const int config_max_recent_roms = 10;
static const int config_max_recent_floppies = 10;
static const int config_max_recent_hard_disks = 10;
static const int config_max_recent_games = 15;
static const int config_max_recent_hosts = 10;
static const int config_floppy_drives = 2;

enum config_ShaderMode
{
    config_ShaderMode_PixelPerfect = 0,
    config_ShaderMode_External = 1
};

enum config_Theme
{
    config_Theme_Light = 0,
    config_Theme_Dark = 1,
    config_Theme_Count = 2
};

enum config_VideoSync
{
    config_VideoSync_Disabled = 0,
    config_VideoSync_Fixed = 1,
    config_VideoSync_VRR = 2
};

enum config_DefaultDisk
{
    config_DefaultDisk_MSDOS = 0,
    config_DefaultDisk_FreeDOS = 1,
    config_DefaultDisk_Custom = 2,
    config_DefaultDisk_None = 3,
    config_DefaultDisk_Count = 4
};

enum config_FloppyChanges
{
    config_FloppyChanges_Off = 0,
    config_FloppyChanges_Image = 1,
    config_FloppyChanges_Copy = 2,
    config_FloppyChanges_Count = 3
};

struct config_Emulator
{
    bool maximized;
    bool fullscreen;
    int fullscreen_mode;
    bool always_show_menu;
    int theme;
    bool paused;
    int save_slot;
    bool start_paused;
    bool power_on_startup;
    bool pause_when_inactive;
    bool preload_cdrom;
    bool dynarec;
    bool bios_boot_menu;
    bool bios_debug_console;
    bool bios_log;
    bool ffwd;
    int ffwd_speed;
    int runahead;
    bool show_info;
    std::string recent_roms[config_max_recent_roms];
    int savestates_dir_option;
    std::string savestates_path;
    int savefiles_dir_option;
    std::string savefiles_path;
    int screenshots_dir_option;
    int video_recordings_dir_option;
    std::string screenshots_path;
    std::string video_recordings_path;
    int window_width;
    int window_height;
    bool show_notifications;
    int notification_duration;
    bool show_drive_activity;
    bool show_drive_activity_cdrom;
    bool show_drive_activity_hard_disk;
    bool show_drive_activity_floppy;
    bool allow_screensaver;
    int mcp_tcp_port;
    std::string mcp_http_address;
    int mouse_sensitivity;
    int floppy_changes;
    bool floppy_write_protected[config_floppy_drives];
    std::string recent_floppies[config_max_recent_floppies];
    int hard_disk_write_protected[GDOX_MAX_HARD_DISKS];
    int hard_disk_default;
    std::string hard_disk_default_path;
    std::string recent_hard_disks[config_max_recent_hard_disks];
};

struct config_FileDialogs
{
    std::string rom;
    std::string states;
    std::string floppies;
    std::string floppy_files;
    std::string hard_disks;
    std::string screenshots;
    std::string recordings;
    std::string debug;
};

struct config_Game
{
    int write_back;
    int on_exit;
    bool auto_save_state;
    bool auto_load_state;
    bool database;
    std::string recent[config_max_recent_games];
};

struct config_Network
{
    std::string address;
    std::string host_address;
    int port;
    std::string name;
    std::string password;
    int machines;
    std::string recent[config_max_recent_hosts];
};

struct config_Machine
{
    int model;
    int cpu_mhz;
    int ram_mb;
    int fpu;
    int floppy_type[config_floppy_drives];
    int sound_card;
    int sound_irq;
    int sound_dma;
    int mpu;
    bool gus;
    int video_card;
    bool voodoo;
    bool voodoo_thread;
    int mouse;
    int cdrom;
    int cdrom_speed;
    int drive_timing;
    bool turbo;
    int network_card;
    int network_base;
    int network_irq;
    int com_link[2];
};

struct config_Monitor
{
    int brightness;
    int contrast;
    int saturation;
    int hue;
    int temperature;
    int gamma;
};

static const config_Monitor config_monitor_defaults = { 0, 100, 100, 0, 6500, 100 };

struct config_Video
{
    int scale;
    int scale_manual;
    int ratio;
    bool native_resolution;
    int cga_output;
    bool fps;
    int sync_mode;
    float background_color[config_Theme_Count][3];
    float background_color_debugger[config_Theme_Count][3];
    int shader_mode;
    std::string shader_preset_path;
    config_Monitor monitor;
    int recording_scale;
    int recording_ratio;
    int recording_quality;
};

struct config_Audio
{
    bool enable;
    bool sync;
    float volumes[GDOX_AUDIO_LEVEL_COUNT];
    bool mutes[GDOX_AUDIO_LEVEL_COUNT];
    int buffer_count;
    int midi_gm_out;
    std::string midi_gm_port;
    int midi_mt32_out;
    std::string midi_mt32_port;
    int midi_default;
    int mt32_rom_dir_option;
    std::string mt32_rom_path;
    int mt32_model;
    int soundfont_option;
    std::string soundfont;
};

struct config_Rewind
{
    bool enabled;
    int frames_per_snapshot;
    int memory_mb;
    float speed;
};

enum config_GamepadMapping
{
    config_GamepadMapping_Off,
    config_GamepadMapping_On,
    config_GamepadMapping_Notify
};

struct config_Input
{
    int joystick_type;
    int automatic_gamepad_mapping;
    int virtual_keyboard_position;
    int virtual_keyboard_opacity;
    std::string keyboard_layout;
};

struct config_Input_Gamepad
{
    bool gamepad_invert_x_axis;
    bool gamepad_invert_y_axis;
    int gamepad_dead_zone;
    int gamepad_buttons[4];
    int gamepad_x_axis;
    int gamepad_y_axis;
    int gamepad_throttle_axis;
};

struct config_Input_Gamepad_Keys
{
    int use;
    int mouse;
    int mouse_speed;
    int dead_zone;
    int targets[GDOX_GAMEPAD_INPUT_COUNT];
};

enum config_HotkeyIndex
{
    config_HotkeyIndex_GameFocus = 0,
    config_HotkeyIndex_MouseCapture,
    config_HotkeyIndex_KeyboardMapper,
    config_HotkeyIndex_KeyMapping,
    config_HotkeyIndex_GamepadLayout,
    config_HotkeyIndex_VirtualKeyboard,
    config_HotkeyIndex_PasteKeystrokes,
    config_HotkeyIndex_Fullscreen,
    config_HotkeyIndex_ShowMainMenu,
    config_HotkeyIndex_OpenROM,
    config_HotkeyIndex_Quit,
    config_HotkeyIndex_PowerOn,
    config_HotkeyIndex_PowerOff,
    config_HotkeyIndex_Reset,
    config_HotkeyIndex_Pause,
    config_HotkeyIndex_FFWD,
    config_HotkeyIndex_Rewind,
    config_HotkeyIndex_Turbo,
    config_HotkeyIndex_SaveState,
    config_HotkeyIndex_LoadState,
    config_HotkeyIndex_SelectSlot1,
    config_HotkeyIndex_SelectSlot2,
    config_HotkeyIndex_SelectSlot3,
    config_HotkeyIndex_SelectSlot4,
    config_HotkeyIndex_SelectSlot5,
    config_HotkeyIndex_Screenshot,
    config_HotkeyIndex_VideoRecording,
    config_HotkeyIndex_Mute,
    config_HotkeyIndex_DebugStepInto,
    config_HotkeyIndex_DebugStepOver,
    config_HotkeyIndex_DebugStepOut,
    config_HotkeyIndex_DebugStepFrame,
    config_HotkeyIndex_DebugContinue,
    config_HotkeyIndex_DebugBreak,
    config_HotkeyIndex_DebugRunToCursor,
    config_HotkeyIndex_DebugBreakpoint,
    config_HotkeyIndex_DebugGoBack,
    config_HotkeyIndex_COUNT
};

struct config_Input_Gamepad_Shortcuts
{
    int gamepad_shortcuts[config_HotkeyIndex_COUNT];
};

struct config_Hotkey
{
    SDL_Scancode key;
    SDL_Keymod mod;
    char str[64];
};

struct config_Debug
{
    bool debug;
    bool show_screen;
    bool show_memory;
    bool show_disassembler;
    bool show_processor;
    bool show_processor_details;
    bool show_x87;
    bool show_call_stack;
    bool show_i386_descriptors;
    bool show_i386_paging;
    bool show_trace_logger;
    bool show_profiler;
    bool trace_counter;
    bool trace_time;
    bool trace_keep_across_resets;
    bool trace_cycles;
    bool trace_linear;
    bool trace_registers;
    bool trace_segments;
    bool trace_flags;
    bool trace_bytes;
    bool trace_cpu_enabled;
    bool trace_cpu;
    bool trace_io;
    bool trace_pic;
    bool trace_timer;
    bool trace_dma;
    bool trace_video;
    bool trace_fm;
    bool trace_pcm;
    bool trace_mixer;
    bool trace_midi;
    bool trace_cdrom;
    bool trace_fdc;
    bool trace_ide;
    bool trace_keyboard;
    bool trace_input;
    bool trace_serial;
    bool trace_parallel;
    bool trace_system;
    bool trace_gus;
    bool trace_voodoo;
    bool trace_net;
    int trace_cpu_interrupt_events;
    int trace_io_events;
    int trace_pic_events;
    int trace_timer_events;
    int trace_dma_events;
    int trace_video_events;
    int trace_fm_events;
    int trace_pcm_events;
    int trace_mixer_events;
    int trace_midi_events;
    int trace_cdrom_events;
    int trace_fdc_events;
    int trace_ide_events;
    int trace_keyboard_events;
    int trace_input_events;
    int trace_serial_events;
    int trace_parallel_events;
    int trace_system_events;
    int trace_gus_events;
    int trace_voodoo_events;
    int trace_net_events;
    int trace_vblank_watch_address;
    int trace_vblank_watch_operation;
    int trace_output;
    int trace_capacity;
    int trace_disk_dir_option;
    int trace_disk_size;
    std::string trace_disk_path;
    std::string trace_filter_code;
    std::string trace_filter_ports;
    std::string trace_filter_interrupts;
    bool show_breakpoints;
    bool show_symbols;
    bool show_rewind;
    bool show_pic;
    bool show_pit;
    bool show_dma;
    bool show_system_control;
    bool show_rtc;
    bool show_bios_log;
    bool show_program;
    bool dev_e9_console;
    bool dev_magic_breakpoint;
    int gdb_port;
    bool show_mouse_joystick;
    bool show_serial_ports;
    bool show_parallel_port;
    bool show_network_card;
    bool show_keyboard;
    bool show_vga;
    bool show_cga;
    bool show_cirrus;
    bool show_cga_registers;
    bool show_cirrus_registers;
    bool show_vga_registers;
    bool show_palettes;
    bool show_vram_viewer;
    int vram_viewer_tab;
    int vram_viewer_zoom;
    bool vram_viewer_show_window;
    int vram_viewer_pitch;
    int vram_viewer_linear_format;
    int vram_viewer_linear_pitch;
    int vram_viewer_linear_start;
    bool vram_viewer_linear_auto_start;
    bool show_voodoo;
    bool show_voodoo_pipeline;
    bool show_voodoo_buffers;
    int voodoo_buffer;
    int voodoo_zoom;
    bool show_opl;
    bool show_sound_blaster;
    bool show_ultrasound;
    bool show_midi;
    bool show_sound_control;
    bool show_cdrom_toc;
    bool show_cdrom_audio;
    bool show_cdrom_drive;
    bool show_floppy_drives;
    bool show_ide;
    bool show_ide_disks;
    bool show_disk_viewer;
    int disk_viewer_drive;
    int disk_viewer_cylinder;
    int disk_viewer_head;
    bool auto_debug_settings;
    bool dis_show_bytes;
    bool dis_show_symbols;
    bool dis_show_segment;
    bool dis_show_auto_symbols;
    bool dis_dim_auto_symbols;
    bool dis_replace_symbols;
    bool dis_replace_labels;
    int dis_look_ahead_count;
    bool step_skip_interrupts;
    int font_type;
    int font_size;
    int scale;
    int ratio;
    bool multi_viewport;
    bool single_instance;
};

EXTERN config_Emulator config_emulator;
EXTERN config_FileDialogs config_file_dialogs;
EXTERN config_Machine config_machine;
EXTERN config_Game config_game;
EXTERN config_Network config_network;
EXTERN config_Video config_video;
EXTERN config_Audio config_audio;
EXTERN config_Rewind config_rewind;
EXTERN config_Input config_input;
EXTERN config_Input_Gamepad config_input_gamepad;
EXTERN config_Input_Gamepad_Shortcuts config_input_gamepad_shortcuts[GDOX_MAX_GAMEPADS];
EXTERN config_Input_Gamepad_Keys config_input_gamepad_keys[GDOX_MAX_GAMEPADS];
EXTERN config_Hotkey config_hotkeys[config_HotkeyIndex_COUNT];
EXTERN config_Debug config_debug;

#endif /* CONFIG_DATA_H */
