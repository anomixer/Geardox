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

#ifndef GUI_FILEDIALOGS_H
#define GUI_FILEDIALOGS_H

#ifdef GUI_FILEDIALOGS_IMPORT
    #define EXTERN
#else
    #define EXTERN extern
#endif

EXTERN void gui_file_dialog_open_rom(void);
EXTERN void gui_file_dialog_open_cdrom_folder(void);
EXTERN void gui_file_dialog_load_state(void);
EXTERN void gui_file_dialog_save_state(void);
EXTERN void gui_file_dialog_choose_savestate_path(void);
EXTERN void gui_file_dialog_choose_savefiles_path(void);
EXTERN void gui_file_dialog_choose_mt32_path(void);
EXTERN void gui_file_dialog_choose_soundfont(void);
EXTERN void gui_file_dialog_open_floppy(int drive);
EXTERN void gui_file_dialog_save_floppy(int drive);
EXTERN void gui_file_dialog_new_floppy(int drive);
EXTERN void gui_file_dialog_new_floppy_folder(int drive);
EXTERN void gui_file_dialog_add_floppy_files(int drive);
EXTERN void gui_file_dialog_attach_hard_disk(int id);
EXTERN void gui_file_dialog_attach_folder(int id);
EXTERN void gui_file_dialog_choose_default_hard_disk(void);
EXTERN void gui_file_dialog_open_game(void);
EXTERN void gui_file_dialog_open_game_folder(void);
EXTERN void gui_file_dialog_save_descriptor(const char* default_path);
EXTERN void gui_file_dialog_import_msdos(void);
EXTERN void gui_file_dialog_import_ultrasnd(void);
EXTERN void gui_file_dialog_import_ultrasnd_folder(void);
EXTERN void gui_file_dialog_import_awe32(void);
EXTERN void gui_file_dialog_import_glide(void);
EXTERN void gui_file_dialog_create_hard_disk(int id);
EXTERN void gui_file_dialog_save_hard_disk(int id, const char* name);
EXTERN void gui_file_dialog_choose_screenshot_path(void);
EXTERN void gui_file_dialog_choose_video_recording_path(void);
EXTERN void gui_file_dialog_save_screenshot(void);
EXTERN void gui_file_dialog_save_vgm(void);
EXTERN void gui_file_dialog_save_video(void);
EXTERN void gui_file_dialog_save_memory_dump(void);
EXTERN void gui_file_dialog_load_memory_dump(void);
EXTERN void gui_file_dialog_save_debug_settings(void);
EXTERN void gui_file_dialog_load_debug_settings(void);
EXTERN void gui_file_dialog_load_symbols(void);
EXTERN void gui_file_dialog_save_log(void);
EXTERN void gui_file_dialog_save_program_output(void);
EXTERN void gui_file_dialog_load_program_symbols(void);
EXTERN void gui_file_dialog_choose_trace_path(void);
EXTERN void gui_file_dialog_save_disassembler(bool full);
EXTERN void gui_file_dialog_process_results(void);
EXTERN bool gui_file_dialog_is_active(void);

#undef GUI_FILEDIALOGS_IMPORT
#undef EXTERN
#endif /* GUI_FILEDIALOGS_H */
