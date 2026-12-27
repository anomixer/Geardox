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

#include "config_macros.h"
#include "hotkeys.h"
#include "shader_preset.h"

static void process_machine_model(config_Operation operation, int* model);
static void process_machine_value(config_Operation operation, const char* key, int* value, const int* values, int count);
static void process_machine_ram(config_Operation operation, int* ram_mb);
static void process_machine_fpu(config_Operation operation, int* fpu);
static void process_machine_voodoo(config_Operation operation, int* voodoo);
static void process_gamepad_choice(config_Operation operation, const char* section, const char* key, int* value,
    const GDOX_Gamepad_Info* infos, int count, int default_value);
static void process_gamepad_target(config_Operation operation, const char* section, int input, int* target);

static inline void process(config_Operation operation)
{
    //**************************************
    // Debug
    //**************************************

    // Debugger
    CONFIG_BOOL("Debug", "Debug", config_debug.debug, false);
    CONFIG_BOOL("Debug", "Screen", config_debug.show_screen, true);
    CONFIG_BOOL("Debug", "Memory", config_debug.show_memory, false);
    CONFIG_BOOL("Debug", "Disassembler", config_debug.show_disassembler, true);
    CONFIG_BOOL("Debug", "Processor", config_debug.show_processor, true);
    CONFIG_BOOL("Debug", "ProcessorDetails", config_debug.show_processor_details, false);
    CONFIG_BOOL("Debug", "FPU", config_debug.show_x87, false);
    CONFIG_BOOL("Debug", "CallStack", config_debug.show_call_stack, false);
    CONFIG_BOOL("Debug", "DescriptorTables", config_debug.show_i386_descriptors, false);
    CONFIG_BOOL("Debug", "Paging", config_debug.show_i386_paging, false);
    CONFIG_BOOL("Debug", "TraceLogger", config_debug.show_trace_logger, false);
    CONFIG_BOOL("Debug", "Profiler", config_debug.show_profiler, false);
    CONFIG_BOOL("Debug", "Breakpoints", config_debug.show_breakpoints, false);
    CONFIG_BOOL("Debug", "Symbols", config_debug.show_symbols, false);
    CONFIG_BOOL("Debug", "Rewind", config_debug.show_rewind, false);
    CONFIG_BOOL("Debug", "Interrupts", config_debug.show_pic, false);
    CONFIG_BOOL("Debug", "Timers", config_debug.show_pit, false);
    CONFIG_BOOL("Debug", "DMA", config_debug.show_dma, false);
    CONFIG_BOOL("Debug", "SystemControl", config_debug.show_system_control, false);
    CONFIG_BOOL("Debug", "RTC", config_debug.show_rtc, false);
    CONFIG_BOOL("Debug", "BIOSLog", config_debug.show_bios_log, false);
    CONFIG_BOOL("Debug", "Program", config_debug.show_program, false);
    CONFIG_BOOL("Debug", "E9Console", config_debug.dev_e9_console, false);
    CONFIG_BOOL("Debug", "MagicBreakpoint", config_debug.dev_magic_breakpoint, false);
    CONFIG_INT_RANGE("Debug", "GDBPort", config_debug.gdb_port, 1234, 1, 65535);
    CONFIG_BOOL("Debug", "MouseJoystick", config_debug.show_mouse_joystick, false);
    CONFIG_BOOL("Debug", "SerialPorts", config_debug.show_serial_ports, false);
    CONFIG_BOOL("Debug", "ParallelPort", config_debug.show_parallel_port, false);
    CONFIG_BOOL("Debug", "NetworkCard", config_debug.show_network_card, false);
    CONFIG_BOOL("Debug", "Keyboard", config_debug.show_keyboard, false);
    CONFIG_BOOL("Debug", "VGA", config_debug.show_vga, false);
    CONFIG_BOOL("Debug", "CGA", config_debug.show_cga, false);
    CONFIG_BOOL("Debug", "Cirrus", config_debug.show_cirrus, false);
    CONFIG_BOOL("Debug", "CGARegisters", config_debug.show_cga_registers, false);
    CONFIG_BOOL("Debug", "CirrusRegisters", config_debug.show_cirrus_registers, false);
    CONFIG_BOOL("Debug", "VGARegisters", config_debug.show_vga_registers, false);
    CONFIG_BOOL("Debug", "Palettes", config_debug.show_palettes, false);
    CONFIG_BOOL("Debug", "VRAMViewer", config_debug.show_vram_viewer, false);
    CONFIG_INT_RANGE("Debug", "VRAMViewerTab", config_debug.vram_viewer_tab, 0, 0, 7);
    CONFIG_INT_RANGE("Debug", "VRAMViewerZoom", config_debug.vram_viewer_zoom, 0, 0, 2);
    CONFIG_BOOL("Debug", "VRAMViewerWindow", config_debug.vram_viewer_show_window, true);
    CONFIG_INT_RANGE("Debug", "VRAMViewerPitch", config_debug.vram_viewer_pitch, 0, 0, 512);
    CONFIG_INT_RANGE("Debug", "VRAMViewerLinearFormat", config_debug.vram_viewer_linear_format, 0, 0, 4);
    CONFIG_INT_RANGE("Debug", "VRAMViewerLinearPitch", config_debug.vram_viewer_linear_pitch, 0, 0, 8192);
    CONFIG_INT_RANGE("Debug", "VRAMViewerLinearStart", config_debug.vram_viewer_linear_start, 0, 0, 0xFFFFF);
    CONFIG_BOOL("Debug", "VRAMViewerLinearAutoStart", config_debug.vram_viewer_linear_auto_start, true);
    CONFIG_BOOL("Debug", "Voodoo", config_debug.show_voodoo, false);
    CONFIG_BOOL("Debug", "VoodooPipeline", config_debug.show_voodoo_pipeline, false);
    CONFIG_BOOL("Debug", "VoodooBuffers", config_debug.show_voodoo_buffers, false);
    CONFIG_INT_RANGE("Debug", "VoodooBuffer", config_debug.voodoo_buffer, 0, 0, 2);
    CONFIG_INT_RANGE("Debug", "VoodooZoom", config_debug.voodoo_zoom, 0, 0, 1);
    CONFIG_BOOL("Debug", "OPL", config_debug.show_opl, false);
    CONFIG_BOOL("Debug", "SoundBlaster", config_debug.show_sound_blaster, false);
    CONFIG_BOOL("Debug", "UltraSound", config_debug.show_ultrasound, false);
    CONFIG_BOOL("Debug", "AWE32", config_debug.show_awe32, false);
    CONFIG_BOOL("Debug", "MIDI", config_debug.show_midi, false);
    CONFIG_BOOL("Debug", "SoundControl", config_debug.show_sound_control, false);
    CONFIG_BOOL("Debug", "CDROMTOC", config_debug.show_cdrom_toc, false);
    CONFIG_BOOL("Debug", "CDROMAudio", config_debug.show_cdrom_audio, false);
    CONFIG_BOOL("Debug", "CDROMDrive", config_debug.show_cdrom_drive, false);
    CONFIG_BOOL("Debug", "FloppyDrives", config_debug.show_floppy_drives, false);
    CONFIG_BOOL("Debug", "IDE", config_debug.show_ide, false);
    CONFIG_BOOL("Debug", "IDEDisks", config_debug.show_ide_disks, false);
    CONFIG_BOOL("Debug", "DiskViewer", config_debug.show_disk_viewer, false);
    CONFIG_INT_RANGE("Debug", "DiskViewerDrive", config_debug.disk_viewer_drive, 0, 0, 1);
    CONFIG_INT_RANGE("Debug", "DiskViewerCylinder", config_debug.disk_viewer_cylinder, 0, 0, 81);
    CONFIG_INT_RANGE("Debug", "DiskViewerHead", config_debug.disk_viewer_head, 0, 0, 1);
    CONFIG_BOOL("Debug", "AutoDebugSettings", config_debug.auto_debug_settings, false);

    // Trace logger
    CONFIG_BOOL("Debug", "TraceCounter", config_debug.trace_counter, true);
    CONFIG_BOOL("Debug", "TraceTime", config_debug.trace_time, false);
    CONFIG_BOOL("Debug", "TraceKeepAcrossResets", config_debug.trace_keep_across_resets, true);
    CONFIG_BOOL("Debug", "TraceCycles", config_debug.trace_cycles, false);
    CONFIG_BOOL("Debug", "TraceLinear", config_debug.trace_linear, false);
    CONFIG_BOOL("Debug", "TraceRegisters", config_debug.trace_registers, false);
    CONFIG_BOOL("Debug", "TraceSegments", config_debug.trace_segments, false);
    CONFIG_BOOL("Debug", "TraceFlags", config_debug.trace_flags, false);
    CONFIG_BOOL("Debug", "TraceBytes", config_debug.trace_bytes, false);
    CONFIG_BOOL("Debug", "TraceCpuEnabled", config_debug.trace_cpu_enabled, true);
    CONFIG_BOOL("Debug", "TraceCpu", config_debug.trace_cpu, true);
    CONFIG_BOOL("Debug", "TraceIo", config_debug.trace_io, false);
    CONFIG_BOOL("Debug", "TracePic", config_debug.trace_pic, false);
    CONFIG_BOOL("Debug", "TraceTimer", config_debug.trace_timer, false);
    CONFIG_BOOL("Debug", "TraceDma", config_debug.trace_dma, false);
    CONFIG_BOOL("Debug", "TraceVideo", config_debug.trace_video, false);
    CONFIG_BOOL("Debug", "TraceFm", config_debug.trace_fm, false);
    CONFIG_BOOL("Debug", "TracePcm", config_debug.trace_pcm, false);
    CONFIG_BOOL("Debug", "TraceMixer", config_debug.trace_mixer, false);
    CONFIG_BOOL("Debug", "TraceMidi", config_debug.trace_midi, false);
    CONFIG_BOOL("Debug", "TraceCdrom", config_debug.trace_cdrom, false);
    CONFIG_BOOL("Debug", "TraceFdc", config_debug.trace_fdc, false);
    CONFIG_BOOL("Debug", "TraceIde", config_debug.trace_ide, false);
    CONFIG_BOOL("Debug", "TraceKeyboard", config_debug.trace_keyboard, false);
    CONFIG_BOOL("Debug", "TraceInput", config_debug.trace_input, false);
    CONFIG_BOOL("Debug", "TraceSerial", config_debug.trace_serial, false);
    CONFIG_BOOL("Debug", "TraceParallel", config_debug.trace_parallel, false);
    CONFIG_BOOL("Debug", "TraceSystem", config_debug.trace_system, false);
    CONFIG_BOOL("Debug", "TraceGUS", config_debug.trace_gus, false);
    CONFIG_BOOL("Debug", "TraceAWE32", config_debug.trace_awe32, false);
    CONFIG_BOOL("Debug", "TraceVoodoo", config_debug.trace_voodoo, false);
    CONFIG_BOOL("Debug", "TraceNet", config_debug.trace_net, false);
    CONFIG_INT_RANGE("Debug", "TraceCpuInterruptEvents", config_debug.trace_cpu_interrupt_events,
        TRACE_CPU_INTERRUPT_EVENT_DEFAULT, 0, TRACE_CPU_INTERRUPT_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceIoEvents", config_debug.trace_io_events, TRACE_IO_EVENT_ALL, 0, TRACE_IO_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TracePicEvents", config_debug.trace_pic_events, TRACE_PIC_EVENT_DEFAULT, 0,
        TRACE_PIC_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceTimerEvents", config_debug.trace_timer_events, TRACE_TIMER_EVENT_DEFAULT, 0,
        TRACE_TIMER_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceDmaEvents", config_debug.trace_dma_events, TRACE_DMA_EVENT_DEFAULT, 0,
        TRACE_DMA_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceVideoEvents", config_debug.trace_video_events, TRACE_VIDEO_EVENT_DEFAULT, 0,
        TRACE_VIDEO_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceFmEvents", config_debug.trace_fm_events, TRACE_FM_EVENT_DEFAULT, 0,
        TRACE_FM_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TracePcmEvents", config_debug.trace_pcm_events, TRACE_PCM_EVENT_DEFAULT, 0,
        TRACE_PCM_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceMixerEvents", config_debug.trace_mixer_events, TRACE_MIXER_EVENT_DEFAULT, 0,
        TRACE_MIXER_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceMidiEvents", config_debug.trace_midi_events, TRACE_MIDI_EVENT_DEFAULT, 0,
        TRACE_MIDI_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceCdromEvents", config_debug.trace_cdrom_events, TRACE_CDROM_EVENT_DEFAULT, 0,
        TRACE_CDROM_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceFdcEvents", config_debug.trace_fdc_events, TRACE_FDC_EVENT_DEFAULT, 0,
        TRACE_FDC_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceIdeEvents", config_debug.trace_ide_events, TRACE_IDE_EVENT_ALL, 0,
        TRACE_IDE_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceKeyboardEvents", config_debug.trace_keyboard_events, TRACE_KEYBOARD_EVENT_DEFAULT, 0,
        TRACE_KEYBOARD_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceInputEvents", config_debug.trace_input_events, TRACE_INPUT_EVENT_DEFAULT, 0,
        TRACE_INPUT_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceSerialEvents", config_debug.trace_serial_events, TRACE_SERIAL_EVENT_DEFAULT, 0,
        TRACE_SERIAL_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceParallelEvents", config_debug.trace_parallel_events, TRACE_PARALLEL_EVENT_DEFAULT,
        0, TRACE_PARALLEL_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceSystemEvents", config_debug.trace_system_events, TRACE_SYSTEM_EVENT_DEFAULT, 0,
        TRACE_SYSTEM_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceGUSEvents", config_debug.trace_gus_events, TRACE_GUS_EVENT_ALL, 0,
        TRACE_GUS_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceAWE32Events", config_debug.trace_awe32_events, TRACE_AWE32_EVENT_DEFAULT, 0,
        TRACE_AWE32_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceVoodooEvents", config_debug.trace_voodoo_events, TRACE_VOODOO_EVENT_ALL, 0,
        TRACE_VOODOO_EVENT_ALL);
    CONFIG_INT_RANGE("Debug", "TraceNetEvents", config_debug.trace_net_events, TRACE_NET_EVENT_DEFAULT, 0,
        TRACE_NET_EVENT_ALL);
    CONFIG_INT("Debug", "TraceVBlankWatchAddress", config_debug.trace_vblank_watch_address, 0);
    CONFIG_INT_RANGE("Debug", "TraceVBlankWatchOperation", config_debug.trace_vblank_watch_operation, 1, 0, 2);
    CONFIG_INT_RANGE("Debug", "TraceOutput", config_debug.trace_output, 0, 0, 1);
    CONFIG_INT_RANGE("Debug", "TraceCapacity", config_debug.trace_capacity, 0, 0, 4);
    CONFIG_INT_RANGE("Debug", "TraceDiskDirOption", config_debug.trace_disk_dir_option, 0, 0, 2);
    CONFIG_INT_RANGE("Debug", "TraceDiskSize", config_debug.trace_disk_size, 2, 0, 6);
    CONFIG_STRING_NOT_EMPTY("Debug", "TraceDiskPath", config_debug.trace_disk_path, config_debug_path);
    CONFIG_STRING("Debug", "TraceFilterCode", config_debug.trace_filter_code, "");
    CONFIG_STRING("Debug", "TraceFilterPorts", config_debug.trace_filter_ports, "");
    CONFIG_STRING("Debug", "TraceFilterInterrupts", config_debug.trace_filter_interrupts, "");

    // Disassembler
    CONFIG_BOOL("Debug", "DisBytes", config_debug.dis_show_bytes, true);
    CONFIG_BOOL("Debug", "DisSymbols", config_debug.dis_show_symbols, true);
    CONFIG_BOOL("Debug", "DisSegment", config_debug.dis_show_segment, true);
    CONFIG_BOOL("Debug", "DisAutoSymbols", config_debug.dis_show_auto_symbols, true);
    CONFIG_BOOL("Debug", "DisDimAutoSymbols", config_debug.dis_dim_auto_symbols, false);
    CONFIG_BOOL("Debug", "DisReplaceSymbols", config_debug.dis_replace_symbols, true);
    CONFIG_BOOL("Debug", "DisReplaceLabels", config_debug.dis_replace_labels, true);
    CONFIG_INT_RANGE("Debug", "DisLookAheadCount", config_debug.dis_look_ahead_count, 20, 0, 100);
    CONFIG_BOOL("Debug", "StepSkipInterrupts", config_debug.step_skip_interrupts, false);

    // Interface
    CONFIG_INT_RANGE("Debug", "FontType", config_debug.font_type, 0, 0, 1);
    CONFIG_INT_RANGE("Debug", "FontSize", config_debug.font_size, 0, 0, 3);
    CONFIG_INT_RANGE("Debug", "Scale", config_debug.scale, 1, 1, 10);
    CONFIG_INT_RANGE("Debug", "AspectRatio", config_debug.ratio, 1, 0, 3);
    CONFIG_BOOL("Debug", "MultiViewport", config_debug.multi_viewport, false);
    CONFIG_BOOL("Debug", "SingleInstance", config_debug.single_instance, false);

    //**************************************
    // Emulator
    //**************************************

    // Window and interface
    CONFIG_BOOL("Emulator", "Maximized", config_emulator.maximized, false);
    CONFIG_BOOL("Emulator", "FullScreen", config_emulator.fullscreen, false);
    CONFIG_INT("Emulator", "FullScreenMode", config_emulator.fullscreen_mode, 0);
    CONFIG_BOOL("Emulator", "AlwaysShowMenu", config_emulator.always_show_menu, false);
    CONFIG_INT_RANGE("Emulator", "Theme", config_emulator.theme, config_Theme_Dark, config_Theme_Light, config_Theme_Dark);
    CONFIG_INT("Emulator", "WindowWidth", config_emulator.window_width, 1050);
    CONFIG_INT("Emulator", "WindowHeight", config_emulator.window_height, 611);
    CONFIG_BOOL("Emulator", "ShowNotifications", config_emulator.show_notifications, true);
    CONFIG_INT_RANGE("Emulator", "NotificationDuration", config_emulator.notification_duration, 4, 3, 10);
    CONFIG_BOOL("Emulator", "ShowDriveActivity", config_emulator.show_drive_activity, true);
    CONFIG_BOOL("Emulator", "ShowDriveActivityCDROM", config_emulator.show_drive_activity_cdrom, true);
    CONFIG_BOOL("Emulator", "ShowDriveActivityHardDisk", config_emulator.show_drive_activity_hard_disk, false);
    CONFIG_BOOL("Emulator", "ShowDriveActivityFloppy", config_emulator.show_drive_activity_floppy, true);
    CONFIG_BOOL("Emulator", "AllowScreenSaver", config_emulator.allow_screensaver, false);

    // Emulation
    CONFIG_INT("Emulator", "FFWD", config_emulator.ffwd_speed, 1);
    CONFIG_INT_RANGE("Emulator", "RunAhead", config_emulator.runahead, 0, 0, 3);
    CONFIG_INT_RANGE("Emulator", "SaveSlot", config_emulator.save_slot, 0, 0, 4);
    CONFIG_BOOL("Emulator", "StartPaused", config_emulator.start_paused, false);
    CONFIG_BOOL("Emulator", "PowerOnAtStartup", config_emulator.power_on_startup, true);
    CONFIG_BOOL("Emulator", "PauseWhenInactive", config_emulator.pause_when_inactive, false);
    CONFIG_BOOL("Emulator", "PreloadCDROM", config_emulator.preload_cdrom, false);
    CONFIG_BOOL("Emulator", "Dynarec", config_emulator.dynarec, true);
    CONFIG_BOOL("Emulator", "BIOSBootMenu", config_emulator.bios_boot_menu, false);
    CONFIG_BOOL("Emulator", "BIOSDebugConsole", config_emulator.bios_debug_console, true);
    CONFIG_BOOL("Emulator", "BIOSLog", config_emulator.bios_log, false);

    // Files and paths
    CONFIG_INT("Emulator", "SaveStatesDirOption", config_emulator.savestates_dir_option, 0);
    CONFIG_STRING_NOT_EMPTY("Emulator", "SaveStatesPath", config_emulator.savestates_path, config_default_save_states_path);
    CONFIG_INT("Emulator", "SaveFilesDirOption", config_emulator.savefiles_dir_option, 0);
    CONFIG_STRING_NOT_EMPTY("Emulator", "SaveFilesPath", config_emulator.savefiles_path, config_default_save_files_path);
    CONFIG_INT("Emulator", "ScreenshotDirOption", config_emulator.screenshots_dir_option, 0);
    CONFIG_STRING_NOT_EMPTY("Emulator", "ScreenshotPath", config_emulator.screenshots_path, config_default_screenshots_path);
    CONFIG_INT("Emulator", "VideoRecordingDirOption", config_emulator.video_recordings_dir_option, 0);
    CONFIG_STRING_NOT_EMPTY("Emulator", "VideoRecordingPath", config_emulator.video_recordings_path,
        config_default_video_recordings_path);
    CONFIG_STRING_ARRAY("Emulator", "RecentROM%d", config_emulator.recent_roms, config_max_recent_roms, "");

    // Floppy drives
    CONFIG_INT_RANGE("Floppy", "RememberChanges", config_emulator.floppy_changes, 2, 0, 2);
    CONFIG_BOOL("Floppy", "Drive1WriteProtected", config_emulator.floppy_write_protected[0], false);
    CONFIG_BOOL("Floppy", "Drive2WriteProtected", config_emulator.floppy_write_protected[1], false);
    CONFIG_STRING_ARRAY("Floppy", "Recent%d", config_emulator.recent_floppies, config_max_recent_floppies, "");

    // Hard disks
    CONFIG_INT_ARRAY("HardDisk", "WriteProtected%d", config_emulator.hard_disk_write_protected, GDOX_MAX_HARD_DISKS, 0);
    CONFIG_STRING_ARRAY("HardDisk", "Recent%d", config_emulator.recent_hard_disks, config_max_recent_hard_disks, "");
    CONFIG_INT_RANGE("HardDisk", "Default", config_emulator.hard_disk_default, 0, 0, 3);
    CONFIG_STRING("HardDisk", "DefaultPath", config_emulator.hard_disk_default_path, "");

    // Games
    CONFIG_INT_RANGE("Game", "WriteBack", config_game.write_back, 0, 0, 1);
    CONFIG_INT_RANGE("Game", "OnExit", config_game.on_exit, 0, 0, 3);
    CONFIG_BOOL("Game", "AutoSaveState", config_game.auto_save_state, false);
    CONFIG_BOOL("Game", "AutoLoadState", config_game.auto_load_state, false);
    CONFIG_BOOL("Game", "Database", config_game.database, true);
    CONFIG_STRING_ARRAY("Game", "Recent%d", config_game.recent, config_max_recent_games, "");
    CONFIG_STRING("Network", "Address", config_network.address, "");
    CONFIG_STRING_NOT_EMPTY("Network", "HostAddress", config_network.host_address, "0.0.0.0");
    CONFIG_INT_RANGE("Network", "Port", config_network.port, 28183, 1, 65535);
    CONFIG_STRING("Network", "Name", config_network.name, "");
    CONFIG_STRING("Network", "Password", config_network.password, "");
    CONFIG_INT_RANGE("Network", "Machines", config_network.machines, 8, 2, 8);
    CONFIG_STRING_ARRAY("Network", "Recent%d", config_network.recent, config_max_recent_hosts, "");

    // File dialogs
    CONFIG_STRING("FileDialogs", "ROM", config_file_dialogs.rom, "");
    CONFIG_STRING("FileDialogs", "States", config_file_dialogs.states, "");
    CONFIG_STRING("FileDialogs", "Floppies", config_file_dialogs.floppies, "");
    CONFIG_STRING("FileDialogs", "FloppyFiles", config_file_dialogs.floppy_files, "");
    CONFIG_STRING("FileDialogs", "HardDisks", config_file_dialogs.hard_disks, "");
    CONFIG_STRING("FileDialogs", "Screenshots", config_file_dialogs.screenshots, "");
    CONFIG_STRING("FileDialogs", "Recordings", config_file_dialogs.recordings, "");
    CONFIG_STRING("FileDialogs", "Debug", config_file_dialogs.debug, "");

    // Services
    CONFIG_INT("Emulator", "MCPTCPPort", config_emulator.mcp_tcp_port, 7777);
    CONFIG_STRING_NOT_EMPTY("Emulator", "MCPHTTPAddress", config_emulator.mcp_http_address, "127.0.0.1");

    // Machine
    process_machine_model(operation, &config_machine.model);
    process_machine_value(operation, "CPUSpeed", &config_machine.cpu_mhz, k_machine_cpu_speeds_mhz, GDOX_MACHINE_CPU_SPEED_COUNT);
    process_machine_ram(operation, &config_machine.ram_mb);
    process_machine_fpu(operation, &config_machine.fpu);
    CONFIG_BOOL("Machine", "PrefetchQueue", config_machine.prefetch, false);
    CONFIG_INT_RANGE("Machine", "FloppyTypeA", config_machine.floppy_type[0], 0, 0, GDOX_FLOPPY_TYPE_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "FloppyTypeB", config_machine.floppy_type[1], 0, 0, GDOX_FLOPPY_TYPE_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "SoundCard", config_machine.sound_card, GDOX_SOUND_CARD_SB16, 0,
        GDOX_SOUND_CARD_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "SoundIRQ", config_machine.sound_irq, k_sound_card_irqs[0], k_sound_card_irqs[0],
        k_sound_card_irqs[1]);
    CONFIG_INT_RANGE("Machine", "SoundDMA", config_machine.sound_dma, k_sound_card_dmas[0], k_sound_card_dmas[0],
        k_sound_card_dmas[1]);
    CONFIG_INT_RANGE("Machine", "MPU401", config_machine.mpu, GDOX_MPU_INTELLIGENT, 0, GDOX_MPU_MODE_COUNT - 1);
    CONFIG_BOOL("Machine", "GUS", config_machine.gus, false);
    CONFIG_BOOL("Machine", "DSS", config_machine.dss, false);
    process_machine_voodoo(operation, &config_machine.voodoo);
    CONFIG_BOOL("Machine", "VoodooThread", config_machine.voodoo_thread, true);
    CONFIG_INT_RANGE("Machine", "Video", config_machine.video_card, GDOX_MACHINE_AUTO, GDOX_MACHINE_AUTO,
        GDOX_VIDEO_CARD_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "Mouse", config_machine.mouse, GDOX_MOUSE_PS2, 0, GDOX_MOUSE_TYPE_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "CDROMDrive", config_machine.cdrom, GDOX_CDROM_SECONDARY_MASTER, 0,
        GDOX_CDROM_POSITION_COUNT - 1);
    CONFIG_BOOL("Machine", "Turbo", config_machine.turbo, true);
    CONFIG_INT_RANGE("Machine", "CDROMSpeed", config_machine.cdrom_speed, GDOX_CDROM_SPEED_4X, 0,
        GDOX_CDROM_SPEED_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "NetworkCard", config_machine.network_card, GDOX_NETWORK_CARD_NONE, 0,
        GDOX_NETWORK_CARD_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "NetworkPort", config_machine.network_base, k_ne2000_default_base, 0x300, 0x360);
    CONFIG_INT_RANGE("Machine", "NetworkIRQ", config_machine.network_irq, k_ne2000_default_irq, 3, 15);
    CONFIG_INT_RANGE("Machine", "COM1Link", config_machine.com_link[0], SERIAL_LINK_NONE, 0, SERIAL_LINK_KIND_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "COM2Link", config_machine.com_link[1], SERIAL_LINK_NONE, 0, SERIAL_LINK_KIND_COUNT - 1);
    CONFIG_INT_RANGE("Machine", "DriveTiming", config_machine.drive_timing, GDOX_MACHINE_AUTO, GDOX_MACHINE_AUTO,
        GDOX_DRIVE_TIMING_COUNT - 1);

    //**************************************
    // Video
    //**************************************

    // Display
    CONFIG_INT("Video", "Scale", config_video.scale, 0);
    CONFIG_INT_RANGE("Video", "ScaleManual", config_video.scale_manual, 1, 1, 20);
    CONFIG_INT_RANGE("Video", "AspectRatio", config_video.ratio, 1, 0, 3);
    CONFIG_BOOL("Video", "NativeResolution", config_video.native_resolution, true);
    CONFIG_INT_RANGE("Video", "CGAOutput", config_video.cga_output, GDOX_CGA_OUTPUT_AUTO, GDOX_CGA_OUTPUT_AUTO,
        GDOX_CGA_OUTPUT_COUNT - 1);
    CONFIG_BOOL("Video", "FPS", config_video.fps, false);
    CONFIG_INT_RANGE("Video", "ShaderMode", config_video.shader_mode, config_ShaderMode_PixelPerfect, config_ShaderMode_PixelPerfect, config_ShaderMode_External);

    if (operation == config_Operation_Write)
    {
        std::string preset_file = get_filename(config_video.shader_preset_path.c_str());
        CONFIG_STRING("Video", "ShaderPresetFile", preset_file, "");
    }
    else
    {
        CONFIG_STRING("Video", "ShaderPresetFile", config_video.shader_preset_path, "");
    }

    CONFIG_INT_RANGE("Video", "MonitorBrightness", config_video.monitor.brightness, config_monitor_defaults.brightness, -100, 100);
    CONFIG_INT_RANGE("Video", "MonitorContrast", config_video.monitor.contrast, config_monitor_defaults.contrast, 50, 200);
    CONFIG_INT_RANGE("Video", "MonitorSaturation", config_video.monitor.saturation, config_monitor_defaults.saturation, 0, 200);
    CONFIG_INT_RANGE("Video", "MonitorHue", config_video.monitor.hue, config_monitor_defaults.hue, -60, 60);
    CONFIG_INT_RANGE("Video", "MonitorTemperature", config_video.monitor.temperature, config_monitor_defaults.temperature, 4000, 12000);
    CONFIG_INT_RANGE("Video", "MonitorGamma", config_video.monitor.gamma, config_monitor_defaults.gamma, 50, 200);

    CONFIG_INT_RANGE("Video", "SyncMode", config_video.sync_mode, config_VideoSync_Fixed, config_VideoSync_Disabled, config_VideoSync_VRR);
    CONFIG_INT_RANGE("Video", "RecordingScale", config_video.recording_scale, 2, 1, 20);
    CONFIG_INT_RANGE("Video", "RecordingAspectRatio", config_video.recording_ratio, 0, 0, 4);
    CONFIG_INT_RANGE("Video", "RecordingQuality", config_video.recording_quality, 2, 0, 4);

    // Background colors
    CONFIG_FLOAT("Video", "BackgroundColorR", config_video.background_color[config_Theme_Dark][0], 0.1f);
    CONFIG_FLOAT("Video", "BackgroundColorG", config_video.background_color[config_Theme_Dark][1], 0.1f);
    CONFIG_FLOAT("Video", "BackgroundColorB", config_video.background_color[config_Theme_Dark][2], 0.1f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerR", config_video.background_color_debugger[config_Theme_Dark][0], 0.2f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerG", config_video.background_color_debugger[config_Theme_Dark][1], 0.2f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerB", config_video.background_color_debugger[config_Theme_Dark][2], 0.2f);
    CONFIG_FLOAT("Video", "BackgroundColorLightR", config_video.background_color[config_Theme_Light][0], 128.0f / 255.0f);
    CONFIG_FLOAT("Video", "BackgroundColorLightG", config_video.background_color[config_Theme_Light][1], 128.0f / 255.0f);
    CONFIG_FLOAT("Video", "BackgroundColorLightB", config_video.background_color[config_Theme_Light][2], 128.0f / 255.0f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerLightR",
                 config_video.background_color_debugger[config_Theme_Light][0],
                 233.0f / 255.0f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerLightG",
                 config_video.background_color_debugger[config_Theme_Light][1],
                 232.0f / 255.0f);
    CONFIG_FLOAT("Video", "BackgroundColorDebuggerLightB",
                 config_video.background_color_debugger[config_Theme_Light][2],
                 230.0f / 255.0f);

    //**************************************
    // Audio
    //**************************************

    CONFIG_BOOL("Audio", "Enable", config_audio.enable, true);
    CONFIG_BOOL("Audio", "Sync", config_audio.sync, true);
    CONFIG_FLOAT_RANGE("Audio", "MasterVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_MASTER], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "FMVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_FM], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "PCMVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_PCM], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "CDDAVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_CDDA], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "BuzzerVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_BUZZER], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "GUSVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_GUS], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "DSSVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_DSS], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "MT32Volume", config_audio.volumes[GDOX_AUDIO_LEVEL_MT32], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "GMVolume", config_audio.volumes[GDOX_AUDIO_LEVEL_GM], 1.0f, 0.0f, 2.0f);
    CONFIG_FLOAT_RANGE("Audio", "AWE32Volume", config_audio.volumes[GDOX_AUDIO_LEVEL_AWE32], 1.0f, 0.0f, 2.0f);
    CONFIG_BOOL("Audio", "FMMute", config_audio.mutes[GDOX_AUDIO_LEVEL_FM], false);
    CONFIG_BOOL("Audio", "PCMMute", config_audio.mutes[GDOX_AUDIO_LEVEL_PCM], false);
    CONFIG_BOOL("Audio", "CDDAMute", config_audio.mutes[GDOX_AUDIO_LEVEL_CDDA], false);
    CONFIG_BOOL("Audio", "BuzzerMute", config_audio.mutes[GDOX_AUDIO_LEVEL_BUZZER], false);
    CONFIG_BOOL("Audio", "GUSMute", config_audio.mutes[GDOX_AUDIO_LEVEL_GUS], false);
    CONFIG_BOOL("Audio", "DSSMute", config_audio.mutes[GDOX_AUDIO_LEVEL_DSS], false);
    CONFIG_BOOL("Audio", "MT32Mute", config_audio.mutes[GDOX_AUDIO_LEVEL_MT32], false);
    CONFIG_BOOL("Audio", "GMMute", config_audio.mutes[GDOX_AUDIO_LEVEL_GM], false);
    CONFIG_BOOL("Audio", "AWE32Mute", config_audio.mutes[GDOX_AUDIO_LEVEL_AWE32], false);
    CONFIG_INT("Audio", "BufferCount", config_audio.buffer_count, 3);
    CONFIG_INT_RANGE("Audio", "MIDIGMOut", config_audio.midi_gm_out, GDOX_MIDI_OUT_BUILTIN, 0, GDOX_MIDI_OUT_COUNT - 1);
    CONFIG_STRING("Audio", "MIDIGMPort", config_audio.midi_gm_port, "");
    CONFIG_INT_RANGE("Audio", "MIDIMT32Out", config_audio.midi_mt32_out, GDOX_MIDI_OUT_BUILTIN, 0, GDOX_MIDI_OUT_COUNT - 1);
    CONFIG_STRING("Audio", "MIDIMT32Port", config_audio.midi_mt32_port, "");
    CONFIG_INT_RANGE("Audio", "MIDIDefault", config_audio.midi_default, 0, 0, GDOX_MIDI_SYNTH_COUNT);
    CONFIG_INT_RANGE("Audio", "MT32ROMDirOption", config_audio.mt32_rom_dir_option, 0, 0, 1);
    CONFIG_STRING("Audio", "MT32ROMPath", config_audio.mt32_rom_path, "");
    CONFIG_INT_RANGE("Audio", "MT32Model", config_audio.mt32_model, GDOX_MT32_MODEL_AUTO, 0, GDOX_MT32_MODEL_COUNT - 1);
    CONFIG_INT_RANGE("Audio", "SoundFontOption", config_audio.soundfont_option, 0, 0, 1);
    CONFIG_STRING("Audio", "SoundFont", config_audio.soundfont, "");

    //**************************************
    // Rewind
    //**************************************

    CONFIG_BOOL("Rewind", "Enabled", config_rewind.enabled, false);
    CONFIG_INT_RANGE("Rewind", "FramesPerSnapshot", config_rewind.frames_per_snapshot, 4, 1, 60);
    CONFIG_INT_RANGE("Rewind", "Memory", config_rewind.memory_mb, 256, 128, 2048);
    CONFIG_FLOAT_RANGE("Rewind", "Speed", config_rewind.speed, 2.0f, 1.0f, 8.0f);

    //**************************************
    // Input
    //**************************************

    CONFIG_INT_RANGE("Input", "Joystick", config_input.joystick_type, GDOX_JOYSTICK_NONE, 0,
        GDOX_JOYSTICK_TYPE_COUNT - 1);
    CONFIG_INT_RANGE("Input", "MouseSensitivity", config_emulator.mouse_sensitivity, 7, 1, 15);
    CONFIG_STRING("Input", "KeyboardLayout", config_input.keyboard_layout, "us");
    CONFIG_INT_RANGE("Input", "VirtualKeyboardPosition", config_input.virtual_keyboard_position, 0, 0, 1);
    CONFIG_INT_RANGE("Input", "VirtualKeyboardOpacity", config_input.virtual_keyboard_opacity, 2, 0, 3);
    CONFIG_BOOL("Input", "AutomaticGamepadMapping", config_input.automatic_gamepad_mapping, true);

    // Gamepad
    CONFIG_BOOL("InputGamepad1", "GamepadInvertX", config_input_gamepad.gamepad_invert_x_axis, false);
    CONFIG_BOOL("InputGamepad1", "GamepadInvertY", config_input_gamepad.gamepad_invert_y_axis, false);
    CONFIG_INT_RANGE("InputGamepad1", "GamepadDeadZone", config_input_gamepad.gamepad_dead_zone, 10, 0, 50);
    CONFIG_INT("InputGamepad1", "GamepadXAxis", config_input_gamepad.gamepad_x_axis, SDL_GAMEPAD_AXIS_LEFTX);
    CONFIG_INT("InputGamepad1", "GamepadYAxis", config_input_gamepad.gamepad_y_axis, SDL_GAMEPAD_AXIS_LEFTY);
    CONFIG_INT("InputGamepad1", "GamepadThrottleAxis", config_input_gamepad.gamepad_throttle_axis, SDL_GAMEPAD_AXIS_RIGHTY);
    CONFIG_INT("InputGamepad1", "GamepadButton1", config_input_gamepad.gamepad_buttons[0], SDL_GAMEPAD_BUTTON_SOUTH);
    CONFIG_INT("InputGamepad1", "GamepadButton2", config_input_gamepad.gamepad_buttons[1], SDL_GAMEPAD_BUTTON_EAST);
    CONFIG_INT("InputGamepad1", "GamepadButton3", config_input_gamepad.gamepad_buttons[2], SDL_GAMEPAD_BUTTON_WEST);
    CONFIG_INT("InputGamepad1", "GamepadButton4", config_input_gamepad.gamepad_buttons[3], SDL_GAMEPAD_BUTTON_NORTH);

    // Gamepad shortcuts
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        char section[32];
        snprintf(section, sizeof(section), "InputGamepadShortcuts%d", i + 1);

        for (int j = 0; j < config_HotkeyIndex_COUNT; j++)
        {
            char key[64];
            snprintf(key, sizeof(key), "Shortcut%s", hotkey_definitions[j].name);
            CONFIG_INT(section, key, config_input_gamepad_shortcuts[i].gamepad_shortcuts[j], SDL_GAMEPAD_BUTTON_INVALID);
        }
    }

    // Gamepad keys
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        char section[32];
        snprintf(section, sizeof(section), "InputGamepad%dKeys", i + 1);
        config_Input_Gamepad_Keys& keys = config_input_gamepad_keys[i];
        process_gamepad_choice(operation, section, "Use", &keys.use, k_gamepad_uses, GDOX_GAMEPAD_USE_COUNT,
            GDOX_GAMEPAD_USE_KEYS);
        process_gamepad_choice(operation, section, "Mouse", &keys.mouse, k_gamepad_mice, GDOX_GAMEPAD_MOUSE_COUNT,
            GDOX_GAMEPAD_MOUSE_LEFT_STICK);
        CONFIG_INT_RANGE(section, "MouseSpeed", keys.mouse_speed, k_gamepad_mouse_speed_default, 1, 15);
        CONFIG_INT_RANGE(section, "DeadZone", keys.dead_zone, k_gamepad_dead_zone_default, 0, 50);

        if ((keys.use == GDOX_GAMEPAD_USE_JOYSTICK) && (i > 0))
            keys.use = GDOX_GAMEPAD_USE_OFF;
        else if ((keys.use == GDOX_GAMEPAD_USE_OFF) && (i == 0))
            keys.use = GDOX_GAMEPAD_USE_KEYS;

        for (int j = 0; j < GDOX_GAMEPAD_INPUT_COUNT; j++)
            process_gamepad_target(operation, section, j, &keys.targets[j]);
    }

    // Hotkeys
    for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
        CONFIG_HOTKEY(hotkey_definitions[i].name, config_hotkeys[i], hotkey_definitions[i].key, hotkeys_default_mod(i));
}

//**************************************
// Emulator-specific behavior
//**************************************

static void before_read(int file_version);
static void after_read(int file_version);
static void before_write(void);
static void after_write(void);
static void before_defaults(void);
static void after_defaults(void);
static void normalize(void);
static void sync_shader_preset_parameter_defaults(void);

static void before_read(int file_version)
{
    UNUSED(file_version);

    if (!config_ini_data["Hotkeys"].has("PasteKeystrokesScancode") &&
        (read_int("Hotkeys", "VideoRecordingScancode", 0) == SDL_SCANCODE_V) &&
        (read_int("Hotkeys", "VideoRecordingMod", 0) == (HOTKEY_PRIMARY_KMOD | SDL_KMOD_SHIFT)))
    {
        config_ini_data["Hotkeys"].remove("VideoRecordingScancode");
        config_ini_data["Hotkeys"].remove("VideoRecordingMod");
    }
}

static void after_read(int file_version)
{
    if (file_version < 2)
    {
        GDOX_Gamepad_Mapping defaults;
        GamepadKeys::GetDefaultMapping(&defaults);

        for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
        {
            const config_Input_Gamepad_Keys& keys = config_input_gamepad_keys[pad];

            if ((keys.use != GDOX_GAMEPAD_USE_KEYS) || (keys.mouse != defaults.mouse) ||
                (memcmp(keys.targets, defaults.targets, sizeof(keys.targets)) != 0))
                config_input.automatic_gamepad_mapping = false;
        }
    }

    hotkeys_validate();
    if (!config_ini_data["Hotkeys"].has("GamepadLayoutScancode"))
        hotkeys_check_default(config_HotkeyIndex_GamepadLayout);
    if (!config_ini_data["Hotkeys"].has("VirtualKeyboardScancode"))
        hotkeys_check_default(config_HotkeyIndex_VirtualKeyboard);
    sync_shader_preset_parameter_defaults();
}

static void before_write(void)
{
    if (config_emulator.ffwd)
        config_audio.sync = true;
}

static void after_write(void)
{
    sync_shader_preset_parameter_defaults();
}

static void before_defaults(void)
{
}

static void after_defaults(void)
{
    config_emulator.paused = false;
    config_emulator.ffwd = false;
    config_emulator.show_info = false;
}

static void normalize(void)
{
#if defined(GDOX_DISABLE_DISASSEMBLER)
    config_debug.debug = false;
#endif
#if !defined(_WIN32)
    if (config_video.sync_mode == config_VideoSync_VRR)
        config_video.sync_mode = config_VideoSync_Fixed;
#endif
}

static void process_machine_model(config_Operation operation, int* model)
{
    bool known = (*model >= 0) && (*model < GDOX_MACHINE_COUNT);
    std::string text = k_machine_profiles[known ? *model : k_machine_default_model].key;
    process_string(operation, "Machine", "Model", &text, k_machine_profiles[k_machine_default_model].key, false);
    *model = k_machine_default_model;

    for (int i = 0; i < GDOX_MACHINE_RELEASE_ORDER_COUNT; i++)
    {
        if (text == k_machine_profiles[k_machine_release_order[i]].key)
            *model = k_machine_release_order[i];
    }
}

static void process_machine_value(config_Operation operation, const char* key, int* value, const int* values, int count)
{
    std::string text = *value > 0 ? std::to_string(*value) : "auto";
    int parsed = 0;
    process_string(operation, "Machine", key, &text, "auto", false);
    *value = GDOX_MACHINE_AUTO;

    if (!parse_int_string(text, &parsed))
        return;

    for (int i = 0; i < count; i++)
    {
        if (parsed == values[i])
            *value = parsed;
    }
}

static void process_gamepad_choice(config_Operation operation, const char* section, const char* key, int* value,
    const GDOX_Gamepad_Info* infos, int count, int default_value)
{
    std::string text = ((*value >= 0) && (*value < count)) ? infos[*value].id : infos[default_value].id;
    process_string(operation, section, key, &text, infos[default_value].id, false);

    text = to_lower_ascii(text);

    *value = default_value;

    for (int i = 0; i < count; i++)
    {
        if (text == infos[i].id)
            *value = i;
    }
}

static void process_gamepad_target(config_Operation operation, const char* section, int input, int* target)
{
    GDOX_Gamepad_Mapping defaults;
    GamepadKeys::GetDefaultMapping(&defaults);
    const char* id = k_gamepad_inputs[input].id;
    std::string key;
    bool upper = true;

    for (int i = 0; id[i] != 0; i++)
    {
        if (id[i] == '_')
        {
            upper = true;
            continue;
        }

        key += (char)((upper && (id[i] >= 'a') && (id[i] <= 'z')) ? id[i] - 32 : id[i]);
        upper = false;
    }

    std::string text = GamepadKeys::GetTargetName(*target);
    process_string(operation, section, key.c_str(), &text, GamepadKeys::GetTargetName(defaults.targets[input]), false);

    text = to_lower_ascii(text);

    int found = GamepadKeys::FindTarget(text.c_str());
    *target = found >= 0 ? found : defaults.targets[input];
}

static void process_machine_ram(config_Operation operation, int* ram_mb)
{
    std::string text = std::to_string(*ram_mb > 0 ? *ram_mb : k_machine_default_ram_mb);
    int parsed = 0;
    process_string(operation, "Machine", "RAM", &text, std::to_string(k_machine_default_ram_mb).c_str(), false);
    *ram_mb = k_machine_default_ram_mb;

    if (!parse_int_string(text, &parsed))
        return;

    for (int i = 0; i < GDOX_MACHINE_RAM_SIZE_COUNT; i++)
    {
        if (parsed == k_machine_ram_sizes_mb[i])
            *ram_mb = parsed;
    }
}

static void process_machine_fpu(config_Operation operation, int* fpu)
{
    std::string text = *fpu == 0 ? "none" : "80387";
    process_string(operation, "Machine", "FPU", &text, "80387", false);
    *fpu = text == "none" ? 0 : 1;
}

static void process_machine_voodoo(config_Operation operation, int* voodoo)
{
    std::string text = std::to_string(*voodoo);
    int parsed = GDOX_VOODOO_NONE;
    bool enabled = false;
    process_string(operation, "Machine", "Voodoo", &text, "0", false);

    if (!parse_int_string(text, &parsed) && parse_bool_string(text, &enabled))
        parsed = enabled ? GDOX_VOODOO_1 : GDOX_VOODOO_NONE;

    *voodoo = CLAMP(parsed, (int)GDOX_VOODOO_NONE, GDOX_VOODOO_COUNT - 1);
}

static void sync_shader_preset_parameter_defaults(void)
{
    static ShaderPreset preset;
    int preset_count = shader_preset_get_bundled_count();

    for (int i = 0; i < preset_count; i++)
    {
        const ShaderPresetInfo* info = shader_preset_get_bundled(i);
        char error[512];
        if (!info || !shader_preset_load(info->path, &preset, error, sizeof(error)))
            continue;

        char preset_file[SHADER_PRESET_MAX_PATH];
        if (!shader_preset_get_config_path(preset.preset_path, preset_file, sizeof(preset_file)))
            continue;

        std::string section = shader_preset_section_name(preset_file);
        int variant = preset.default_variant;

        if (preset.variant_count > 0)
        {
            if (config_ini_data[section].has("Variant"))
            {
                int index = shader_preset_find_variant(&preset, config_ini_data[section]["Variant"].c_str());
                if (index >= 0)
                    variant = index;
            }
            else
            {
                write_string(section.c_str(), "Variant", preset.variants[variant].name);
            }
        }

        for (int j = 0; j < preset.parameter_count; j++)
        {
            ShaderPresetParameter* parameter = &preset.parameters[j];
            if (config_ini_data[section].has(parameter->name))
                continue;

            write_shader_float(section.c_str(), parameter->name, shader_preset_get_variant_value(&preset, variant, j));
        }
    }
}
