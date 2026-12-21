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

#ifndef GAMEPAD_H
#define GAMEPAD_H

#include <SDL3/SDL.h>
#include "geardox.h"

#ifdef GAMEPAD_IMPORT
    #define EXTERN
#else
    #define EXTERN extern
#endif

#define GAMEPAD_VBTN_AXIS_BASE 1000
#define GAMEPAD_VBTN_AXIS_THRESHOLD 3000

struct Gamepad_Binding
{
    std::string action;
    std::string keys;
    int source;
    int shortcut;
    bool mouse;
};

struct Gamepad_Detected_Info
{
    SDL_JoystickID id;
    const char* name;
    char guid_str[64];
};

EXTERN SDL_Gamepad* gamepad_controller[GDOX_MAX_GAMEPADS];
EXTERN int gamepad_added_mappings;
EXTERN int gamepad_updated_mappings;

EXTERN bool gamepad_init(void);
EXTERN void gamepad_destroy(void);
EXTERN void gamepad_load_mappings(void);
EXTERN void gamepad_add(void);
EXTERN void gamepad_remove(SDL_JoystickID instance_id);
EXTERN void gamepad_assign(int slot, SDL_JoystickID instance_id);
EXTERN bool gamepad_keyboard_captured(int pad);
EXTERN void gamepad_check_shortcuts(int controller);
EXTERN bool gamepad_get_button(SDL_Gamepad* controller, int mapping);
EXTERN int gamepad_get_detected(Gamepad_Detected_Info* out_list, int max_count);
EXTERN int gamepad_get_use(int pad);
EXTERN int gamepad_get_base_use(int pad);
EXTERN void gamepad_set_use(int pad, int use);
EXTERN int gamepad_get_mouse(int pad);
EXTERN int gamepad_get_base_mouse(int pad);
EXTERN void gamepad_set_mouse(int pad, int mouse);
EXTERN int gamepad_get_target(int pad, int input);
EXTERN void gamepad_set_target(int pad, int input, int target);
EXTERN void gamepad_reset_targets(int pad);
EXTERN void gamepad_release_keys(void);
EXTERN int gamepad_get_shortcut(int pad, int input);
EXTERN bool gamepad_has_automatic_mapping(int pad);
EXTERN void gamepad_update_keys(void);
EXTERN void gamepad_get_state(int pad, GDOX_Gamepad_State* state);
EXTERN void gamepad_get_binding(int pad, int input, Gamepad_Binding* binding);
EXTERN const char* gamepad_get_input_name(int pad, int input);

#undef GAMEPAD_IMPORT
#undef EXTERN
#endif /* GAMEPAD_H */
