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

#define GUI_FILEDIALOGS_IMPORT
#include "gui_filedialogs.h"
#include "emu_dev.h"
#include "debug/gui_debug_program.h"

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "application.h"
#include "config.h"
#include "emu.h"
#include "emu_midi.h"
#include "emu_synth.h"
#include "gui.h"
#include "gui_actions.h"
#include "gui_notifications.h"
#include "debug/gui_debug.h"
#include "debug/gui_debug_disassembler.h"
#include "debug/gui_debug_trace_logger.h"
#include "debug/gui_debug_memory.h"
#include "gui_menus.h"
#include "gui_floppy.h"
#include "gui_hard_disks.h"
#include "gui_game.h"
#include "gui_dos.h"
#include "utils.h"
#include "drive/floppy_image.h"
#include "media/media_file.h"

enum FileDialogID
{
    FileDialog_None = 0,
    FileDialog_OpenMedia,
    FileDialog_OpenCdRomFolder,
    FileDialog_LoadState,
    FileDialog_SaveState,
    FileDialog_ChooseSavestatePath,
    FileDialog_ChooseSavefilesPath,
    FileDialog_ChooseMT32Path,
    FileDialog_ChooseSoundFont,
    FileDialog_OpenFloppy,
    FileDialog_SaveFloppy,
    FileDialog_NewFloppy,
    FileDialog_NewFloppyFolder,
    FileDialog_AddFloppyFiles,
    FileDialog_AttachHardDisk,
    FileDialog_AttachFolder,
    FileDialog_ChooseDefaultHardDisk,
    FileDialog_OpenGame,
    FileDialog_SaveDescriptor,
    FileDialog_ImportMSDOS,
    FileDialog_ImportUltraSound,
    FileDialog_ImportUltraSoundFolder,
    FileDialog_ImportAWE32,
    FileDialog_ImportGlide,
    FileDialog_CreateHardDisk,
    FileDialog_SaveHardDisk,
    FileDialog_ChooseScreenshotPath,
    FileDialog_ChooseVideoRecordingPath,
    FileDialog_SaveScreenshot,
    FileDialog_SaveVGM,
    FileDialog_SaveVideo,
    FileDialog_SaveMemoryDump,
    FileDialog_LoadMemoryDump,
    FileDialog_SaveDebugSettings,
    FileDialog_LoadDebugSettings,
    FileDialog_LoadSymbols,
    FileDialog_SaveLog,
    FileDialog_ChooseTracePath,
    FileDialog_SaveDisassemblerFull,
    FileDialog_SaveDisassemblerVisible,
    FileDialog_SaveProgramOutput,
    FileDialog_LoadProgramSymbols
};

static FileDialogID pending_dialog_id = FileDialog_None;
static std::string pending_dialog_path;
static std::vector<std::string> pending_dialog_files;
static bool dialog_active = false;
static int dialog_floppy_drive = 0;
static int dialog_hard_disk_id = 0;
static bool pending_refocus_window = false;

struct FileDialogResult
{
    FileDialogID id;
    std::vector<std::string> files;
    int filter;
};

static SDL_Mutex* dialog_mutex = NULL;
static FileDialogResult* finished_dialog = NULL;

#if !defined(__APPLE__)
static bool was_exclusive_fullscreen = false;
#endif

static bool begin_dialog(void);
static std::string* get_dialog_folder(FileDialogID id);
static const char* get_dialog_location(FileDialogID id);
static void remember_dialog_location(FileDialogID id, const char* path);
static void show_open_file_dialog(FileDialogID id, const SDL_DialogFileFilter* filters, int filter_count,
    bool allow_many = false);
static void show_save_file_dialog(FileDialogID id, const SDL_DialogFileFilter* filters, int filter_count);
static void SDLCALL file_dialog_callback(void* userdata, const char* const* filelist, int filter);
static void finish_dialog(void);
static void complete_dialog(const FileDialogResult& result);
static void process_dialog_result(FileDialogID id, const char* path, const std::vector<std::string>& files);

void gui_file_dialog_open_rom(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "CD-ROM Images", "cue;ins;chd;iso;gog;zip;m3u" }
    };
    show_open_file_dialog(FileDialog_OpenMedia, filters, 1);
}

void gui_file_dialog_open_cdrom_folder(void)
{
    if (!begin_dialog())
        return;

    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_OpenCdRomFolder, application_sdl_window,
        get_dialog_location(FileDialog_OpenCdRomFolder), false);
}

void gui_file_dialog_choose_screenshot_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_emulator.screenshots_path.empty() ? NULL : config_emulator.screenshots_path.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseScreenshotPath,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_choose_video_recording_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path =
        config_emulator.video_recordings_path.empty() ? NULL : config_emulator.video_recordings_path.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseVideoRecordingPath,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_save_screenshot(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "PNG Files", "png" } };
    show_save_file_dialog(FileDialog_SaveScreenshot, filters, 1);
}

void gui_file_dialog_save_log(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Log Files", "txt" } };
    show_save_file_dialog(FileDialog_SaveLog, filters, 1);
}

void gui_file_dialog_save_program_output(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Text Files", "txt" } };
    show_save_file_dialog(FileDialog_SaveProgramOutput, filters, 1);
}

void gui_file_dialog_load_program_symbols(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Symbol Files", "map;sym;nm;txt" } };
    show_open_file_dialog(FileDialog_LoadProgramSymbols, filters, 1);
}

void gui_file_dialog_save_disassembler(bool full)
{
    if (!begin_dialog())
        return;

    FileDialogID id = full ? FileDialog_SaveDisassemblerFull : FileDialog_SaveDisassemblerVisible;
    static const SDL_DialogFileFilter filters[] = { { "Text Files", "txt" } };
    show_save_file_dialog(id, filters, 1);
}

void gui_file_dialog_choose_trace_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_debug.trace_disk_path.empty() ? NULL : config_debug.trace_disk_path.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseTracePath, application_sdl_window,
        default_path, false);
}

void gui_file_dialog_load_symbols(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Symbol Files", "sym;txt;map" } };
    show_open_file_dialog(FileDialog_LoadSymbols, filters, 1);
}

void gui_file_dialog_save_vgm(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "VGM Files", "vgm" } };
    show_save_file_dialog(FileDialog_SaveVGM, filters, 1);
}

void gui_file_dialog_save_video(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "AVI Files", "avi" } };
    show_save_file_dialog(FileDialog_SaveVideo, filters, 1);
}

void gui_file_dialog_load_state(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Save State Files", "state;state1;state2;state3;state4;state5" }
    };
    show_open_file_dialog(FileDialog_LoadState, filters, 1);
}

void gui_file_dialog_save_state(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Save State Files", "state" } };
    show_save_file_dialog(FileDialog_SaveState, filters, 1);
}

void gui_file_dialog_choose_savestate_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_emulator.savestates_path.empty() ? NULL : config_emulator.savestates_path.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseSavestatePath,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_choose_savefiles_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_emulator.savefiles_path.empty() ? NULL : config_emulator.savefiles_path.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseSavefilesPath,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_choose_mt32_path(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = emu_synth_get_mt32_folder()[0] != 0 ? emu_synth_get_mt32_folder() : NULL;
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ChooseMT32Path,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_choose_soundfont(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Sound Banks", "sf2;sf3" } };
    show_open_file_dialog(FileDialog_ChooseSoundFont, filters, 1);
}

void gui_file_dialog_open_floppy(int drive)
{
    if (!begin_dialog())
        return;

    dialog_floppy_drive = drive;
    static const SDL_DialogFileFilter filters[] = {
        { "Floppy Images", "img;ima;vfd;flp;dsk;d77;d88;hdm;xdf;mfm;bin;zip;m3u" }
    };
    show_open_file_dialog(FileDialog_OpenFloppy, filters, 1);
}

void gui_file_dialog_save_floppy(int drive)
{
    if (!begin_dialog())
        return;

    dialog_floppy_drive = drive;
    static const SDL_DialogFileFilter filters[] = {
        { "D77 Images", "d77;d88" },
        { "Raw Images", "img;ima;vfd;flp;dsk" }
    };
    show_save_file_dialog(FileDialog_SaveFloppy, filters, 2);
}

void gui_file_dialog_new_floppy(int drive)
{
    if (!begin_dialog())
        return;

    dialog_floppy_drive = drive;
    static const SDL_DialogFileFilter filters[] = {
        { "D77 Images", "d77" },
        { "Raw Images", "img;ima;vfd;flp;dsk" }
    };
    show_save_file_dialog(FileDialog_NewFloppy, filters, 2);
}

void gui_file_dialog_new_floppy_folder(int drive)
{
    if (!begin_dialog())
        return;

    dialog_floppy_drive = drive;
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_NewFloppyFolder, application_sdl_window,
        get_dialog_location(FileDialog_NewFloppyFolder), false);
}

void gui_file_dialog_add_floppy_files(int drive)
{
    if (!begin_dialog())
        return;

    dialog_floppy_drive = drive;
    show_open_file_dialog(FileDialog_AddFloppyFiles, NULL, 0, true);
}

void gui_file_dialog_attach_hard_disk(int id)
{
    if (!begin_dialog())
        return;

    dialog_hard_disk_id = id;
    static const SDL_DialogFileFilter filters[] = {
        { "Hard Disk Images and ZIP Files", "hdd;img;vhd;hdm;chd;h0;h1;h2;h3;zip" },
        { "All Files", "*" }
    };
    show_open_file_dialog(FileDialog_AttachHardDisk, filters, 2);
}

void gui_file_dialog_choose_default_hard_disk(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Hard Disk Images", "hdd;img;vhd;hdm;chd;h0;h1;h2;h3" },
        { "All Files", "*" }
    };
    show_open_file_dialog(FileDialog_ChooseDefaultHardDisk, filters, 2);
}

void gui_file_dialog_attach_folder(int id)
{
    if (!begin_dialog())
        return;

    dialog_hard_disk_id = id;
    const char* default_path = config_file_dialogs.hard_disks.empty() ? NULL : config_file_dialogs.hard_disks.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_AttachFolder, application_sdl_window,
        default_path, false);
}

void gui_file_dialog_open_game(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Games: Descriptors, ZIP Files and DOS Programs", "gdox;zip;exe;com;bat" }
    };
    show_open_file_dialog(FileDialog_OpenGame, filters, 1);
}

void gui_file_dialog_open_game_folder(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_file_dialogs.rom.empty() ? NULL : config_file_dialogs.rom.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_OpenGame, application_sdl_window,
        default_path, false);
}

void gui_file_dialog_save_descriptor(const char* default_path)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Game Descriptors", "gdox" }
    };
    SDL_ShowSaveFileDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_SaveDescriptor, application_sdl_window,
        filters, 1, IsValidPointer(default_path) && (default_path[0] != 0) ? default_path : NULL);
}

void gui_file_dialog_import_msdos(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Disk Images and ZIP Files", "img;ima;vfd;flp;dsk;xdf;d77;d88;hdm;mfm;zip" }
    };
    show_open_file_dialog(FileDialog_ImportMSDOS, filters, 1);
}

void gui_file_dialog_import_ultrasnd(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "Install Disks, Disk Images and ZIP Files", "zip;img;ima;vfd;flp;dsk;xdf;d77;d88;hdm;mfm;001;002;003;004;005;006" },
        { "All Files", "*" }
    };
    show_open_file_dialog(FileDialog_ImportUltraSound, filters, 2);
}

void gui_file_dialog_import_ultrasnd_folder(void)
{
    if (!begin_dialog())
        return;

    const char* default_path = config_file_dialogs.floppies.empty() ? NULL : config_file_dialogs.floppies.c_str();
    SDL_ShowOpenFolderDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_ImportUltraSoundFolder,
        application_sdl_window, default_path, false);
}

void gui_file_dialog_import_awe32(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "AWE32 ROMs", "raw;rom;bin" },
        { "All Files", "*" }
    };
    show_open_file_dialog(FileDialog_ImportAWE32, filters, 2);
}

void gui_file_dialog_import_glide(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = {
        { "3dfx Driver Packages and GLIDE2X.OVL", "zip;exe;ovl;ov_" },
        { "All Files", "*" }
    };
    show_open_file_dialog(FileDialog_ImportGlide, filters, 2);
}

void gui_file_dialog_create_hard_disk(int id)
{
    if (!begin_dialog())
        return;

    dialog_hard_disk_id = id;
    static const SDL_DialogFileFilter filters[] = {
        { "Hard Disk Images", "hdd;h0;h1;h2;h3" }
    };
    show_save_file_dialog(FileDialog_CreateHardDisk, filters, 1);
}

void gui_file_dialog_save_hard_disk(int id, const char* name)
{
    if (!begin_dialog())
        return;

    dialog_hard_disk_id = id;
    const char* folder = get_dialog_location(FileDialog_SaveHardDisk);
    std::string path = path_join(IsValidPointer(folder) ? folder : "", name);
    static const SDL_DialogFileFilter filters[] = {
        { "Hard Disk Images", "hdd;img" }
    };
    SDL_ShowSaveFileDialog(file_dialog_callback, (void*)(intptr_t)FileDialog_SaveHardDisk, application_sdl_window,
        filters, 1, path.c_str());
}

void gui_file_dialog_save_memory_dump(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Binary Files", "bin" } };
    show_save_file_dialog(FileDialog_SaveMemoryDump, filters, 1);
}

void gui_file_dialog_load_memory_dump(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Binary Files", "bin;rom;dat" } };
    show_open_file_dialog(FileDialog_LoadMemoryDump, filters, 1);
}

void gui_file_dialog_save_debug_settings(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Geardox Debug Settings", "gdoxdebug" } };
    show_save_file_dialog(FileDialog_SaveDebugSettings, filters, 1);
}

void gui_file_dialog_load_debug_settings(void)
{
    if (!begin_dialog())
        return;

    static const SDL_DialogFileFilter filters[] = { { "Geardox Debug Settings", "gdoxdebug" } };
    show_open_file_dialog(FileDialog_LoadDebugSettings, filters, 1);
}

void gui_file_dialog_process_results(void)
{
    finish_dialog();

    bool refocus_window = pending_refocus_window && !dialog_active;

#if !defined(__APPLE__)
    if (was_exclusive_fullscreen && !dialog_active)
    {
        was_exclusive_fullscreen = false;
        application_trigger_fullscreen(true);
    }
#endif

    if (pending_dialog_id != FileDialog_None)
    {
        FileDialogID id = pending_dialog_id;
        std::string path = pending_dialog_path;
        std::vector<std::string> files = pending_dialog_files;
        pending_dialog_id = FileDialog_None;
        pending_dialog_path.clear();
        pending_dialog_files.clear();
        remember_dialog_location(id, path.c_str());
        process_dialog_result(id, path.c_str(), files);
    }

    if (refocus_window)
    {
        pending_refocus_window = false;
        application_refocus_window();
    }
}

bool gui_file_dialog_is_active(void)
{
    finish_dialog();
    return dialog_active;
}

static bool begin_dialog(void)
{
    finish_dialog();

    if (dialog_active || (pending_dialog_id != FileDialog_None))
        return false;

    if (!IsValidPointer(dialog_mutex))
        dialog_mutex = SDL_CreateMutex();

    if (!IsValidPointer(dialog_mutex))
        return false;

    dialog_active = true;

#if !defined(__APPLE__)
    if (config_emulator.fullscreen && config_emulator.fullscreen_mode == 1)
    {
        was_exclusive_fullscreen = true;
        application_trigger_fullscreen(false);
    }
#endif

    return true;
}

static std::string* get_dialog_folder(FileDialogID id)
{
    switch (id)
    {
        case FileDialog_OpenMedia:
        case FileDialog_OpenCdRomFolder:
        case FileDialog_OpenGame:
            return &config_file_dialogs.rom;
        case FileDialog_LoadState:
        case FileDialog_SaveState:
            return &config_file_dialogs.states;
        case FileDialog_OpenFloppy:
        case FileDialog_SaveFloppy:
        case FileDialog_NewFloppy:
        case FileDialog_ImportMSDOS:
        case FileDialog_ImportUltraSound:
        case FileDialog_ImportUltraSoundFolder:
        case FileDialog_ImportAWE32:
        case FileDialog_ImportGlide:
            return &config_file_dialogs.floppies;
        case FileDialog_NewFloppyFolder:
        case FileDialog_AddFloppyFiles:
            return &config_file_dialogs.floppy_files;
        case FileDialog_AttachHardDisk:
        case FileDialog_AttachFolder:
        case FileDialog_ChooseDefaultHardDisk:
        case FileDialog_CreateHardDisk:
        case FileDialog_SaveHardDisk:
            return &config_file_dialogs.hard_disks;
        case FileDialog_SaveScreenshot:
            return &config_file_dialogs.screenshots;
        case FileDialog_SaveVGM:
        case FileDialog_SaveVideo:
            return &config_file_dialogs.recordings;
        case FileDialog_LoadSymbols:
        case FileDialog_SaveMemoryDump:
        case FileDialog_LoadMemoryDump:
        case FileDialog_SaveDebugSettings:
        case FileDialog_LoadDebugSettings:
        case FileDialog_SaveLog:
        case FileDialog_SaveDisassemblerFull:
        case FileDialog_SaveDisassemblerVisible:
        case FileDialog_SaveProgramOutput:
        case FileDialog_LoadProgramSymbols:
            return &config_file_dialogs.debug;
        default:
            return NULL;
    }
}

static const char* get_dialog_location(FileDialogID id)
{
    std::string* folder = get_dialog_folder(id);

    if (IsValidPointer(folder) && path_exists(folder->c_str()))
        return folder->c_str();

    return path_exists(config_file_dialogs.rom.c_str()) ? config_file_dialogs.rom.c_str() : NULL;
}

static void remember_dialog_location(FileDialogID id, const char* path)
{
    std::string* folder = get_dialog_folder(id);

    if (!IsValidPointer(folder))
        return;

    std::string location(path);

    if (!MediaFile::IsDirectory(path))
        location.erase(location.find_last_of("/\\") + 1);
    else if (location.find_last_of("/\\") != location.size() - 1)
    {
        // Windows file dialogs take a location without a trailing separator as a file name
#if defined(_WIN32)
        location += '\\';
#else
        location += '/';
#endif
    }

    *folder = location;
}

static void show_open_file_dialog(FileDialogID id, const SDL_DialogFileFilter* filters, int filter_count,
    bool allow_many)
{
    SDL_ShowOpenFileDialog(file_dialog_callback, (void*)(intptr_t)id, application_sdl_window, filters, filter_count,
        get_dialog_location(id), allow_many);
}

static void show_save_file_dialog(FileDialogID id, const SDL_DialogFileFilter* filters, int filter_count)
{
    SDL_ShowSaveFileDialog(file_dialog_callback, (void*)(intptr_t)id, application_sdl_window, filters, filter_count,
        get_dialog_location(id));
}

static void SDLCALL file_dialog_callback(void* userdata, const char* const* filelist, int filter)
{
    FileDialogResult* result = new FileDialogResult();
    result->id = (FileDialogID)(intptr_t)userdata;
    result->filter = filter;

    for (int i = 0; filelist && filelist[i]; i++)
        result->files.push_back(filelist[i]);

    SDL_LockMutex(dialog_mutex);
    SafeDelete(finished_dialog);
    finished_dialog = result;
    SDL_UnlockMutex(dialog_mutex);
}

static void finish_dialog(void)
{
    if (!IsValidPointer(dialog_mutex))
        return;

    SDL_LockMutex(dialog_mutex);
    FileDialogResult* result = finished_dialog;
    finished_dialog = NULL;
    SDL_UnlockMutex(dialog_mutex);

    if (!IsValidPointer(result))
        return;

    complete_dialog(*result);
    delete result;
}

static void complete_dialog(const FileDialogResult& result)
{
    dialog_active = false;
    pending_refocus_window = true;

    if (result.files.empty() || result.files[0].empty())
        return;

    FileDialogID id = result.id;
    pending_dialog_files = result.files;
    pending_dialog_id = id;
    pending_dialog_path = result.files[0];

    if (id == FileDialog_SaveState)
        append_extension_if_missing(pending_dialog_path, ".state");
    else if (id == FileDialog_SaveScreenshot)
        append_extension_if_missing(pending_dialog_path, ".png");
    else if (id == FileDialog_SaveVGM)
        append_extension_if_missing(pending_dialog_path, ".vgm");
    else if (id == FileDialog_SaveVideo)
        append_extension_if_missing(pending_dialog_path, ".avi");
    else if (id == FileDialog_SaveDescriptor)
        append_extension_if_missing(pending_dialog_path, ".gdox");
    else if (id == FileDialog_SaveMemoryDump)
        append_extension_if_missing(pending_dialog_path, ".bin");
    else if (id == FileDialog_SaveDebugSettings)
        append_extension_if_missing(pending_dialog_path, ".gdoxdebug");
    else if (id == FileDialog_SaveLog || id == FileDialog_SaveDisassemblerFull || id == FileDialog_SaveDisassemblerVisible ||
        id == FileDialog_SaveProgramOutput)
        append_extension_if_missing(pending_dialog_path, ".txt");
    else if (id == FileDialog_CreateHardDisk)
    {
        if (!path_has_extension(pending_dialog_path))
            pending_dialog_path += ".hdd";
    }
    else if (id == FileDialog_SaveHardDisk)
    {
        if (!ends_with_no_case(pending_dialog_path.c_str(), ".img"))
            append_extension_if_missing(pending_dialog_path, ".hdd");
    }
    else if (id == FileDialog_SaveFloppy || id == FileDialog_NewFloppy)
    {
        if (!FloppyImage::IsSaveName(pending_dialog_path.c_str()))
            pending_dialog_path += result.filter == 1 ? ".img" : ".d77";
    }
}

static void process_dialog_result(FileDialogID id, const char* path, const std::vector<std::string>& files)
{
    switch (id)
    {
        case FileDialog_OpenMedia:
            gui_load_rom(path);
            break;
        case FileDialog_OpenCdRomFolder:
            gui_load_cdrom_folder(path);
            break;
        case FileDialog_ChooseScreenshotPath:
            strncpy_fit(gui_screenshots_path, path, sizeof(gui_screenshots_path));
            config_emulator.screenshots_path = path;
            break;
        case FileDialog_ChooseVideoRecordingPath:
            strncpy_fit(gui_video_recordings_path, path, sizeof(gui_video_recordings_path));
            config_emulator.video_recordings_path = path;
            break;
        case FileDialog_LoadState:
            gui_action_load_state(path);
            break;
        case FileDialog_SaveState:
            gui_action_save_state(path);
            break;

        case FileDialog_ChooseSavestatePath:
            strncpy_fit(gui_savestates_path, path, sizeof(gui_savestates_path));
            config_emulator.savestates_path = path;
            update_savestates_data();
            break;
        case FileDialog_ChooseSavefilesPath:
            strncpy_fit(gui_savefiles_path, path, sizeof(gui_savefiles_path));
            config_emulator.savefiles_path = path;
            break;
        case FileDialog_ChooseMT32Path:
            strncpy_fit(gui_mt32_path, path, sizeof(gui_mt32_path));
            config_audio.mt32_rom_path = path;
            emu_synth_scan_mt32();
            emu_midi_update_port();
            break;
        case FileDialog_ChooseSoundFont:
            strncpy_fit(gui_soundfont_path, path, sizeof(gui_soundfont_path));
            config_audio.soundfont = path;
            emu_synth_find_soundfont();
            emu_midi_update_port();
            break;
        case FileDialog_OpenFloppy:
            gui_floppy_dialog_insert(dialog_floppy_drive, path);
            break;
        case FileDialog_SaveFloppy:
            gui_floppy_dialog_save_as(dialog_floppy_drive, path);
            break;
        case FileDialog_NewFloppy:
            gui_floppy_dialog_new_blank(dialog_floppy_drive, path);
            break;
        case FileDialog_NewFloppyFolder:
            gui_floppy_dialog_new_folder(dialog_floppy_drive, path);
            break;
        case FileDialog_AddFloppyFiles:
            gui_floppy_dialog_add_files(dialog_floppy_drive, files);
            break;
        case FileDialog_AttachHardDisk:
        case FileDialog_AttachFolder:
            gui_hard_disks_dialog_attach(dialog_hard_disk_id, path);
            break;
        case FileDialog_CreateHardDisk:
            gui_hard_disks_dialog_create(dialog_hard_disk_id, path);
            break;
        case FileDialog_SaveHardDisk:
            gui_hard_disks_dialog_save(dialog_hard_disk_id, path);
            break;
        case FileDialog_ChooseDefaultHardDisk:
            gui_hard_disks_dialog_default(path);
            break;
        case FileDialog_OpenGame:
            gui_load_rom(path);
            break;
        case FileDialog_SaveDescriptor:
            gui_game_dialog_save_descriptor(path);
            break;
        case FileDialog_ImportMSDOS:
            gui_dos_dialog_import_msdos(path);
            break;
        case FileDialog_ImportUltraSound:
        case FileDialog_ImportUltraSoundFolder:
            gui_dos_dialog_import_ultrasnd(path);
            break;
        case FileDialog_ImportAWE32:
            gui_dos_dialog_import_awe32(path);
            break;
        case FileDialog_ImportGlide:
            gui_dos_dialog_import_glide(path);
            break;
        case FileDialog_SaveScreenshot:
            gui_action_save_screenshot(path);
            break;
        case FileDialog_SaveVGM:
            if (emu_start_vgm_recording(path))
                gui_notify(gui_NotificationInfo, ICON_MD_FIBER_MANUAL_RECORD, "VGM recording started", path, "vgm");
            else
                gui_notify(gui_NotificationError, NULL, "Unable to start VGM recording", path, "vgm");
            break;
        case FileDialog_SaveVideo:
            gui_action_start_video_recording(path);
            break;
        case FileDialog_SaveMemoryDump:
            if (gui_debug_memory_save_dump(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_SAVE, "Memory dump saved", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to save memory dump", path);
            break;
        case FileDialog_LoadMemoryDump:
            if (gui_debug_memory_load_dump(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_FILE_UPLOAD, "Memory dump loaded", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to load memory dump", path);
            break;
        case FileDialog_SaveDebugSettings:
            if (gui_debug_save_settings(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_BUG_REPORT, "Debug settings saved", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to save debug settings", path);
            break;
        case FileDialog_LoadDebugSettings:
            if (gui_debug_load_settings(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_BUG_REPORT, "Debug settings loaded", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to load debug settings", path);
            break;
        case FileDialog_SaveProgramOutput:
            if (gui_debug_program_save_output(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_DESCRIPTION, "Program console saved", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to save the program console", path);
            break;
        case FileDialog_LoadProgramSymbols:
        {
            int count = emu_dev_load_program_symbols(path);

            if (count >= 0)
                gui_notify(gui_NotificationSuccess, ICON_MD_DESCRIPTION, "Program symbols loaded", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to load the program symbols", path);
            break;
        }
        case FileDialog_SaveLog:
            if (gui_debug_save_log(path))
                gui_notify(gui_NotificationSuccess, ICON_MD_DESCRIPTION, "Trace log saved", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to save the trace log", path);
            break;
        case FileDialog_ChooseTracePath:
            gui_debug_trace_logger_set_output_directory(path);
            break;
        case FileDialog_SaveDisassemblerFull:
        case FileDialog_SaveDisassemblerVisible:
            if (gui_debug_save_disassembler(path, id == FileDialog_SaveDisassemblerFull))
                gui_notify(gui_NotificationSuccess, ICON_MD_CODE, "Disassembly saved", path);
            else
                gui_notify(gui_NotificationError, NULL, "Unable to save the disassembly", path);
            break;
        case FileDialog_LoadSymbols:
        {
            int skipped = 0;
            int count = gui_debug_load_symbols(path, &skipped);

            if (count >= 0)
            {
                char message[64];

                if (skipped > 0)
                    snprintf(message, sizeof(message), "%d symbols loaded, %d lines skipped", count, skipped);
                else
                    snprintf(message, sizeof(message), "%d symbols loaded", count);

                gui_notify(skipped > 0 ? gui_NotificationWarning : gui_NotificationSuccess, ICON_MD_LABEL, message, path);
            }
            else
                gui_notify(gui_NotificationError, NULL, "Unable to load symbols", path);

            break;
        }
        default:
            break;
    }
}
