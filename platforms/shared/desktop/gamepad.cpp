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

#include <SDL3/SDL.h>
#include <fstream>
#include "geardox.h"
#include "config.h"
#include "emu.h"
#include "emu_game.h"
#include "gui.h"
#include "gui_gamepad.h"
#include "gui_filedialogs.h"
#include "gui_notifications.h"
#include "hotkeys.h"
#include "utils.h"

#define GAMEPAD_IMPORT
#include "gamepad.h"

static u32 notified_pads = 0;
static bool gamepad_shortcut_prev[GDOX_MAX_GAMEPADS][config_HotkeyIndex_COUNT] = { };

static const int k_gamepad_key_buttons[GDOX_GAMEPAD_INPUT_LEFT_STICK_UP] =
{
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    GAMEPAD_VBTN_AXIS_BASE + SDL_GAMEPAD_AXIS_LEFT_TRIGGER, GAMEPAD_VBTN_AXIS_BASE + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START
};

static bool is_shortcut_handled_by_lower_port(int controller, int shortcut);
static void notify_gamepad(int player, SDL_Gamepad* controller, bool connected);
static void disconnect_gamepad(int pad);
static int get_pad_use(int pad, int use);

bool gamepad_init(void)
{
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
        InitPointer(gamepad_controller[i]);
    gamepad_load_mappings();
    gamepad_add();
    return true;
}

void gamepad_destroy(void)
{
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (IsValidPointer(gamepad_controller[i]))
        {
            SDL_CloseGamepad(gamepad_controller[i]);
        }
    }
}

void gamepad_load_mappings(void)
{
    std::string db_path;
    char exe_path[1024] = { };
    get_executable_path(exe_path, sizeof(exe_path));

    if (exe_path[0] != '\0')
    {
        db_path = std::string(exe_path) + "/gamecontrollerdb.txt";
    }
    else
    {
        db_path = "gamecontrollerdb.txt";
    }

    std::ifstream file;
    open_ifstream_utf8(file, db_path.c_str(), std::ios::in);
    if (!file.is_open())
    {
        open_ifstream_utf8(file, "gamecontrollerdb.txt", std::ios::in);
    }

    int added_mappings = 0;
    int updated_mappings = 0;
    int line_number = 0;
    char platform_field[64] = { };
    snprintf(platform_field, 64, "platform:%s", SDL_GetPlatform());

    if (file.is_open())
    {
        Debug("Loading gamecontrollerdb.txt file");
        std::string line;
        while (std::getline(file, line))
        {
            line_number++;

            size_t comment = line.find_first_of('#');
            if (comment != std::string::npos)
                line = line.substr(0, comment);

            size_t first = line.find_first_not_of(" \t\r\n");
            if (first == std::string::npos)
                continue;

            size_t last = line.find_last_not_of(" \t\r\n");
            line = line.substr(first, last - first + 1);

            size_t platform_pos = line.find("platform:Mac OS X");
            if (platform_pos != std::string::npos)
                line.replace(platform_pos, 17, "platform:macOS");

            if ((line.find("platform:") != std::string::npos) && (line.find(platform_field) == std::string::npos))
                continue;

            int result = SDL_AddGamepadMapping(line.c_str());

            if (result == 1)
                added_mappings++;
            else if (result == 0)
                updated_mappings++;
            else if (result == -1)
            {
                Error("Unable to load game controller mapping in line %d from gamecontrollerdb.txt", line_number);
                SDL_ERROR("SDL_AddGamepadMapping");
            }
        }
        file.close();
    }
    else
    {
        Error("Game controller database not found (gamecontrollerdb.txt)!!");
        return;
    }

    Log("Added %d new game controller mappings from gamecontrollerdb.txt", added_mappings);
    Log("Updated %d game controller mappings from gamecontrollerdb.txt", updated_mappings);

    gamepad_added_mappings = added_mappings;
    gamepad_updated_mappings = updated_mappings;
}

void gamepad_add(void)
{
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (IsValidPointer(gamepad_controller[i]))
        {
            SDL_Joystick* js = SDL_GetGamepadJoystick(gamepad_controller[i]);

            if (!IsValidPointer(js) || !SDL_JoystickConnected(js))
            {
                disconnect_gamepad(i);
                Debug("Game controller %d closed when adding a new gamepad", i);
            }
        }
    }

    bool player_connected[GDOX_MAX_GAMEPADS] = { };

    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        player_connected[i] = IsValidPointer(gamepad_controller[i]);
    }

    bool all_slots_filled = true;
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (!player_connected[i])
        {
            all_slots_filled = false;
            break;
        }
    }
    if (all_slots_filled)
        return;

    int gamepad_count = 0;
    SDL_JoystickID* gamepads = SDL_GetGamepads(&gamepad_count);

    for (int i = 0; i < gamepad_count; i++)
    {
        SDL_JoystickID joystick_id = gamepads[i];

        bool already_assigned = false;
        for (int p = 0; p < GDOX_MAX_GAMEPADS; p++)
        {
            if (player_connected[p])
            {
                SDL_JoystickID player_id = SDL_GetJoystickID(SDL_GetGamepadJoystick(gamepad_controller[p]));
                if (player_id == joystick_id)
                {
                    already_assigned = true;
                    break;
                }
            }
        }

        if (already_assigned)
            continue;

        SDL_Gamepad* controller = SDL_OpenGamepad(joystick_id);
        if (!IsValidPointer(controller))
        {
            Log("Warning: Unable to open game controller %d!\n", i);
            Log("SDL Error: SDL_OpenGamepad (%s:%d) - %s", __FILE__, __LINE__, SDL_GetError());
            SDL_ClearError();
            continue;
        }

        bool assigned = false;
        for (int p = 0; p < GDOX_MAX_GAMEPADS; p++)
        {
            if (!player_connected[p])
            {
                gamepad_controller[p] = controller;
                player_connected[p] = true;
                Debug("Game controller %d assigned to Player %d", i, p+1);
                notify_gamepad(p, controller, true);
                assigned = true;
                break;
            }
        }

        if (!assigned)
        {
            SDL_CloseGamepad(controller);
            Debug("Game controller %d detected but all player slots are full", i);
        }

        all_slots_filled = true;
        for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
        {
            if (!player_connected[i])
            {
                all_slots_filled = false;
                break;
            }
        }
        if (all_slots_filled)
            break;
    }

    SDL_free(gamepads);
}

void gamepad_remove(SDL_JoystickID instance_id)
{
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (gamepad_controller[i] != NULL)
        {
            SDL_JoystickID current_id = SDL_GetJoystickID(SDL_GetGamepadJoystick(gamepad_controller[i]));
            if (current_id == instance_id)
            {
                notify_gamepad(i, gamepad_controller[i], false);
                disconnect_gamepad(i);
                Debug("Game controller %d disconnected from slot %d", instance_id, i);
            }
        }
    }
}

void gamepad_assign(int slot, SDL_JoystickID instance_id)
{
    if (slot < 0 || slot >= GDOX_MAX_GAMEPADS)
        return;

    if (instance_id == 0)
    {
        if (IsValidPointer(gamepad_controller[slot]))
        {
            disconnect_gamepad(slot);
            Debug("Player %d controller set to None", slot + 1);
        }
        return;
    }

    if (IsValidPointer(gamepad_controller[slot]))
    {
        SDL_JoystickID current_id = SDL_GetJoystickID(SDL_GetGamepadJoystick(gamepad_controller[slot]));
        if (current_id == instance_id)
            return;
    }

    if (IsValidPointer(gamepad_controller[slot]))
    {
        disconnect_gamepad(slot);
    }

    SDL_Gamepad* controller = SDL_OpenGamepad(instance_id);
    if (!IsValidPointer(controller))
    {
        Log("SDL_OpenGamepad failed for instance_id %d", instance_id);
        Log("SDL Error: SDL_OpenGamepad (%s:%d) - %s", __FILE__, __LINE__, SDL_GetError());
        SDL_ClearError();
        return;
    }

    gamepad_controller[slot] = controller;
    Debug("Game controller %d assigned to Player %d", instance_id, slot + 1);
}

int gamepad_get_detected(Gamepad_Detected_Info* out_list, int max_count)
{
    int gamepad_count = 0;
    SDL_JoystickID* gamepads = SDL_GetGamepads(&gamepad_count);
    int result = 0;

    for (int i = 0; i < gamepad_count && result < max_count; i++)
    {
        Gamepad_Detected_Info info;
        info.id = gamepads[i];
        const char* name = SDL_GetGamepadNameForID(gamepads[i]);
        info.name = name ? name : "Unknown";
        SDL_GUID guid = SDL_GetJoystickGUIDForID(gamepads[i]);
        SDL_GUIDToString(guid, info.guid_str, sizeof(info.guid_str));
        out_list[result] = info;
        result++;
    }

    SDL_free(gamepads);
    return result;
}

bool gamepad_keyboard_captured(int pad)
{
    GeardoxCore* core = emu_get_core();
    if (!IsValidPointer(core))
        return false;

    VirtualKeyboard* keyboard = core->GetVirtualKeyboard();
    for (int i = 0; i < GDOX_MAX_GAMEPADS; i++)
    {
        if (keyboard->IsPadCaptured(i) && (i == pad ||
            (gamepad_controller[i] && gamepad_controller[i] == gamepad_controller[pad])))
            return true;
    }

    return false;
}

static bool is_keyboard_control(int mapping)
{
    for (int i = GDOX_GAMEPAD_INPUT_A; i <= GDOX_GAMEPAD_INPUT_R1; i++)
    {
        if (mapping == k_gamepad_key_buttons[i])
            return true;
    }

    return mapping == SDL_GAMEPAD_BUTTON_BACK || mapping == SDL_GAMEPAD_BUTTON_START;
}

void gamepad_check_shortcuts(int controller)
{
    SDL_Gamepad* sdl_controller = gamepad_controller[controller];

    for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
    {
        int mapping = config_input_gamepad_shortcuts[controller].gamepad_shortcuts[i];
        bool pressed = (mapping != SDL_GAMEPAD_BUTTON_INVALID) && gamepad_get_button(sdl_controller, mapping);
        bool& previous = gamepad_shortcut_prev[controller][i];

        if (pressed == previous)
            continue;

        previous = pressed;

        if (pressed && (gui_file_dialog_is_active() || !SDL_GetKeyboardFocus()))
            continue;

        if (pressed && (gui_in_use || (ImGui::GetIO().WantCaptureKeyboard && !gui_main_window_active)) &&
            ((i != config_HotkeyIndex_GamepadLayout) || !gui_gamepad_layout_focused()))
            continue;

        if (pressed && gamepad_keyboard_captured(controller) &&
            (i != config_HotkeyIndex_VirtualKeyboard || is_keyboard_control(mapping)))
            continue;

        if (pressed && is_shortcut_handled_by_lower_port(controller, i))
            continue;

        if (i == config_HotkeyIndex_VirtualKeyboard && pressed)
            emu_virtual_keyboard_toggle(controller);
        else if (hotkey_definitions[i].flags & HOTKEY_FLAG_HOLD)
            hotkeys_set_held((config_HotkeyIndex)i, controller, pressed);
        else if (pressed)
            gui_hotkey((config_HotkeyIndex)i, true);
    }
}

bool gamepad_get_button(SDL_Gamepad* controller, int mapping)
{
    if (!IsValidPointer(controller))
        return false;

    if (mapping >= 0 && mapping < SDL_GAMEPAD_BUTTON_COUNT)
        return SDL_GetGamepadButton(controller, (SDL_GamepadButton)mapping) != 0;

    if (mapping >= GAMEPAD_VBTN_AXIS_BASE)
    {
        int axis = mapping - GAMEPAD_VBTN_AXIS_BASE;
        if (axis < 0 || axis >= SDL_GAMEPAD_AXIS_COUNT)
            return false;

        Sint16 value = SDL_GetGamepadAxis(controller, (SDL_GamepadAxis)axis);
        return value > GAMEPAD_VBTN_AXIS_THRESHOLD;
    }

    return false;
}

static void release_keys(int pad)
{
    GeardoxCore* core = emu_get_core();
    if (IsValidPointer(core))
        core->GetGamepadKeys()->Release(pad);
}

void gamepad_release_keys(void)
{
    for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
        release_keys(pad);

    notified_pads = 0;
}

static void disconnect_gamepad(int pad)
{
    if (emu_virtual_keyboard_is_open() && emu_get_core()->GetVirtualKeyboard()->GetPad() == pad)
        emu_get_core()->GetVirtualKeyboard()->Close();

    release_keys(pad);
    notified_pads &= ~(1u << pad);

    for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
    {
        if (gamepad_shortcut_prev[pad][i] && (hotkey_definitions[i].flags & HOTKEY_FLAG_HOLD))
            hotkeys_set_held((config_HotkeyIndex)i, pad, false);

        gamepad_shortcut_prev[pad][i] = false;
    }

    SDL_CloseGamepad(gamepad_controller[pad]);
    gamepad_controller[pad] = NULL;
}

int gamepad_get_use(int pad)
{
    const GDOX_Gamepad_Game* game = emu_game_get_gamepad(pad);
    int use = (IsValidPointer(game) && (game->use >= 0)) ? game->use : config_input_gamepad_keys[pad].use;
    return get_pad_use(pad, use);
}

int gamepad_get_base_use(int pad)
{
    const GDOX_Gamepad_Game* base = emu_game_get_base_gamepad(pad);
    int use = (IsValidPointer(base) && (base->use >= 0)) ? base->use : config_input_gamepad_keys[pad].use;
    return get_pad_use(pad, use);
}

void gamepad_set_use(int pad, int use)
{
    release_keys(pad);

    if (emu_game_is_open())
        emu_game_set_gamepad(pad, "use", use >= 0 ? k_gamepad_uses[use].id : NULL);
    else
        config_input_gamepad_keys[pad].use = use;
}

int gamepad_get_mouse(int pad)
{
    const GDOX_Gamepad_Game* game = emu_game_get_gamepad(pad);
    int mouse = (IsValidPointer(game) && (game->mouse >= 0)) ? game->mouse : config_input_gamepad_keys[pad].mouse;
    return CLAMP(mouse, 0, GDOX_GAMEPAD_MOUSE_COUNT - 1);
}

int gamepad_get_base_mouse(int pad)
{
    const GDOX_Gamepad_Game* base = emu_game_get_base_gamepad(pad);
    int mouse = (IsValidPointer(base) && (base->mouse >= 0)) ? base->mouse : config_input_gamepad_keys[pad].mouse;
    return CLAMP(mouse, 0, GDOX_GAMEPAD_MOUSE_COUNT - 1);
}

void gamepad_set_mouse(int pad, int mouse)
{
    release_keys(pad);

    if (emu_game_is_open())
        emu_game_set_gamepad(pad, "mouse", mouse >= 0 ? k_gamepad_mice[mouse].id : NULL);
    else
        config_input_gamepad_keys[pad].mouse = mouse;
}

int gamepad_get_target(int pad, int input)
{
    const GDOX_Gamepad_Game* game = emu_game_get_gamepad(pad);
    return (IsValidPointer(game) && (game->targets[input] >= 0)) ? game->targets[input] :
        config_input_gamepad_keys[pad].targets[input];
}

void gamepad_set_target(int pad, int input, int target)
{
    release_keys(pad);

    if (emu_game_is_open())
        emu_game_set_gamepad(pad, k_gamepad_inputs[input].id, GamepadKeys::GetTargetName(target));
    else
        config_input_gamepad_keys[pad].targets[input] = target;
}

void gamepad_reset_targets(int pad)
{
    release_keys(pad);

    if (emu_game_is_open())
        emu_game_set_gamepad(pad, NULL, NULL);
    else
    {
        GDOX_Gamepad_Mapping defaults;
        GamepadKeys::GetDefaultMapping(&defaults);
        memcpy(config_input_gamepad_keys[pad].targets, defaults.targets, sizeof(defaults.targets));
    }
}

static bool automatic_input(const GDOX_Gamepad_Game& base, const GDOX_Gamepad_Game& changes, int mouse, int input)
{
    if (GamepadKeys::MovesMouse(mouse, input))
        return changes.mouse < 0 && base.mouse >= 0;

    return changes.targets[input] < 0 && base.targets[input] > GDOX_GAMEPAD_TARGET_NONE;
}

static int find_shortcut(int pad, int input)
{
    if (input >= GDOX_GAMEPAD_INPUT_LEFT_STICK_UP)
        return -1;

    int button = k_gamepad_key_buttons[input];

    for (int p = 0; p < GDOX_MAX_GAMEPADS; p++)
    {
        if (p != pad && (!IsValidPointer(gamepad_controller[pad]) || gamepad_controller[p] != gamepad_controller[pad]))
            continue;

        for (int i = 0; i < config_HotkeyIndex_COUNT; i++)
        {
            if (config_input_gamepad_shortcuts[p].gamepad_shortcuts[i] == button)
                return i;
        }
    }

    return -1;
}

int gamepad_get_shortcut(int pad, int input)
{
    const GDOX_Gamepad_Game* base = emu_game_get_base_gamepad(pad);

    if (!IsValidPointer(base) || !emu_game_is_from_database())
        return -1;

    const GDOX_Gamepad_Game& changes = emu_game_get_disk()->GetOverrides().GetInfo().gamepads[pad];
    return automatic_input(*base, changes, gamepad_get_mouse(pad), input) ? find_shortcut(pad, input) : -1;
}

const char* gamepad_get_input_name(int pad, int input)
{
    SDL_Gamepad* controller = gamepad_controller[pad];

    if (IsValidPointer(controller) && (input <= GDOX_GAMEPAD_INPUT_Y))
    {
        switch (SDL_GetGamepadButtonLabel(controller, (SDL_GamepadButton)k_gamepad_key_buttons[input]))
        {
            case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
            case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
            case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
            case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
            default: break;
        }
    }

    if ((input >= GDOX_GAMEPAD_INPUT_L1) && (input <= GDOX_GAMEPAD_INPUT_START))
    {
        SDL_GamepadType type = IsValidPointer(controller) ? SDL_GetGamepadType(controller) : SDL_GAMEPAD_TYPE_STANDARD;
        const int index = input - GDOX_GAMEPAD_INPUT_L1;
        static const char* const standard[] = { "LB", "RB", "LT", "RT", "L3", "R3", "Back", "Start" };
        static const char* const nintendo[] = { "L", "R", "ZL", "ZR", "L3", "R3", "-", "+" };

        if ((type >= SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) && (type <= SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR))
            return nintendo[index];

        if ((type == SDL_GAMEPAD_TYPE_PS4) || (type == SDL_GAMEPAD_TYPE_PS5))
        {
            if (input == GDOX_GAMEPAD_INPUT_BACK)
                return type == SDL_GAMEPAD_TYPE_PS5 ? "Create" : "Share";
            if (input == GDOX_GAMEPAD_INPUT_START)
                return "Options";
        }
        else if (type != SDL_GAMEPAD_TYPE_PS3)
            return standard[index];
    }

    return k_gamepad_inputs[input].name;
}

void gamepad_get_binding(int pad, int input, Gamepad_Binding* binding)
{
    const char* section = GameDescriptor::GetGamepadSection(pad);
    binding->mouse = GamepadKeys::MovesMouse(gamepad_get_mouse(pad), input);
    binding->source = emu_game_get_source(section, binding->mouse ? "mouse" : k_gamepad_inputs[input].id);
    binding->shortcut = gamepad_get_shortcut(pad, input);
    binding->action.clear();
    binding->keys.clear();

    if (binding->shortcut >= 0)
    {
        binding->action = hotkey_definitions[binding->shortcut].label;
        binding->keys = "Shortcut";
        binding->source = Emu_Game_Source_User;
        return;
    }

    if (binding->mouse)
    {
        binding->action = "Move pointer";
        binding->keys = "Mouse";
        return;
    }

    int target = gamepad_get_target(pad, input);
    GeardoxCore* core = emu_get_core();

    if ((target > GDOX_KEY_NONE) && (target < GDOX_KEY_COUNT) && IsValidPointer(core))
    {
        GDOX_Key_Map_Layer layer;
        GDOX_Key_Map_Entry entry = core->GetKeyMap()->GetPadEntry((GDOX_Keys)target, &layer);

        if (layer == GDOX_KEY_MAP_USER)
            binding->source = Emu_Game_Source_Change;
        else if ((layer == GDOX_KEY_MAP_GAME) && (binding->source != Emu_Game_Source_Change))
            binding->source = Emu_Game_Source_Descriptor;

        for (int i = 0; i < entry.count; i++)
        {
            if (i > 0)
                binding->keys += " + ";
            binding->keys += GamepadKeys::GetTargetLabel(entry.keys[i]);
        }

        target = entry.count == 1 ? entry.keys[0] : (int)GDOX_GAMEPAD_TARGET_NONE;
    }
    else
        binding->keys = GamepadKeys::GetTargetLabel(target);

    if (binding->keys.empty())
        binding->keys = "None";

    if (emu_game_is_open())
    {
        GameDisk* disk = emu_game_get_disk();
        binding->action = disk->GetOverrides().GetGamepadLabel(pad, input, target);

        if (binding->action.empty() && IsValidPointer(emu_game_get_base_gamepad(pad)))
            binding->action = disk->GetBase().GetGamepadLabel(pad, input, target);
    }
}

void gamepad_update_keys(void)
{
    bool active = !gui_in_use && !gui_dialog_in_use && !emu_key_mapper_is_open() && !emu_is_empty();
    bool notify = config_input.automatic_gamepad_mapping == config_GamepadMapping_Notify;
    VirtualKeyboard* keyboard = emu_get_core()->GetVirtualKeyboard();
    u32 mapped_pads = 0;

    for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
    {
        if (!keyboard->IsPadCaptured(pad))
            continue;

        mapped_pads |= notified_pads & (1u << pad);
        if (pad == keyboard->GetPad() && (!active || !SDL_GetKeyboardFocus()))
            keyboard->ReleaseAll();
        else
        {
            GDOX_Gamepad_State state;
            GDOX_Runtime_Info info;
            gamepad_get_state(pad, &state);
            emu_get_runtime(info);
            keyboard->UpdateGamepad(pad, state, info.frame_time);
        }
    }

    for (int pad = 0; pad < GDOX_MAX_GAMEPADS; pad++)
    {
        GDOX_Gamepad_State state = { };
        SDL_Gamepad* controller = gamepad_controller[pad];
        bool keys = gamepad_get_use(pad) == GDOX_GAMEPAD_USE_KEYS;
        bool available = keys && IsValidPointer(controller) && !gamepad_keyboard_captured(pad);

        if (active && available)
            gamepad_get_state(pad, &state);

        const GDOX_Gamepad_Game* game = emu_game_get_gamepad(pad);
        const GDOX_Gamepad_Game* base = available && emu_game_is_from_database() ? emu_game_get_base_gamepad(pad) : NULL;
        const GDOX_Gamepad_Game& changes = emu_game_get_disk()->GetOverrides().GetInfo().gamepads[pad];
        const config_Input_Gamepad_Keys& user = config_input_gamepad_keys[pad];
        GDOX_Gamepad_Mapping mapping;
        mapping.mouse = keys ? gamepad_get_mouse(pad) : (int)GDOX_GAMEPAD_MOUSE_OFF;
        mapping.mouse_speed = game && game->mouse_speed >= 0 ? game->mouse_speed : user.mouse_speed;
        mapping.dead_zone = game && game->mouse_dead_zone >= 0 ? game->mouse_dead_zone : user.dead_zone;

        for (int i = 0; i < GDOX_GAMEPAD_INPUT_COUNT; i++)
        {
            mapping.targets[i] = game && game->targets[i] >= 0 ? game->targets[i] : user.targets[i];

            bool pressed = (state.buttons & (1u << i)) != 0;
            bool check_mapping = notify && !(mapped_pads & (1u << pad));

            if (base && (pressed || check_mapping) && automatic_input(*base, changes, mapping.mouse, i))
            {
                if (find_shortcut(pad, i) >= 0)
                    state.buttons &= ~(1u << i);
                else
                    mapped_pads |= 1u << pad;
            }
        }

        emu_gamepad_update(pad, state, mapping);
    }

    if (active && notify && mapped_pads && !notified_pads)
    {
        gui_notify(gui_NotificationInfo, ICON_MD_GAMEPAD, "Gamepad mapping loaded",
            format_string("%s (Keyboard and Mouse)\nSome commands may need the keyboard.", emu_game_get_name()).c_str(),
            "gamepad_mapping");
    }

    if (active)
        notified_pads = notify ? mapped_pads : 0;
}

static bool is_shortcut_handled_by_lower_port(int controller, int shortcut)
{
    if (!IsValidPointer(gamepad_controller[controller]))
        return false;

    for (int i = 0; i < controller; i++)
    {
        if (gamepad_controller[i] == gamepad_controller[controller] &&
            config_input_gamepad_shortcuts[i].gamepad_shortcuts[shortcut] ==
            config_input_gamepad_shortcuts[controller].gamepad_shortcuts[shortcut])
            return true;
    }

    return false;
}

static void notify_gamepad(int player, SDL_Gamepad* controller, bool connected)
{
    const char* name = SDL_GetGamepadName(controller);
    char detail[256];
    snprintf(detail, sizeof(detail), "Host Gamepad %d: %s", player + 1, IsValidPointer(name) ? name : "Unknown");
    gui_notify(gui_NotificationInfo, ICON_MD_GAMEPAD, connected ? "Gamepad connected" : "Gamepad disconnected", detail);
}

void gamepad_get_state(int pad, GDOX_Gamepad_State* state)
{
    SDL_Gamepad* controller = gamepad_controller[pad];
    memset(state, 0, sizeof(*state));

    if (!IsValidPointer(controller))
        return;

    for (int i = 0; i < GDOX_GAMEPAD_INPUT_LEFT_STICK_UP; i++)
    {
        if (gamepad_get_button(controller, k_gamepad_key_buttons[i]))
            state->buttons |= 1u << i;
    }

    state->axes[GDOX_GAMEPAD_AXIS_LEFT_X] = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTX);
    state->axes[GDOX_GAMEPAD_AXIS_LEFT_Y] = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTY);
    state->axes[GDOX_GAMEPAD_AXIS_RIGHT_X] = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTX);
    state->axes[GDOX_GAMEPAD_AXIS_RIGHT_Y] = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTY);
}

static int get_pad_use(int pad, int use)
{
    if (pad == 0)
        return use == GDOX_GAMEPAD_USE_JOYSTICK ? GDOX_GAMEPAD_USE_JOYSTICK : GDOX_GAMEPAD_USE_KEYS;

    return use == GDOX_GAMEPAD_USE_OFF ? GDOX_GAMEPAD_USE_OFF : GDOX_GAMEPAD_USE_KEYS;
}
