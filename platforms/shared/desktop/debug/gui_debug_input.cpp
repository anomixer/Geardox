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

#define GUI_DEBUG_INPUT_IMPORT
#include "gui_debug_input.h"

#include "imgui.h"
#include "geardox.h"
#include "input/input.h"
#include "input/i8042.h"
#include "input/keyboard.h"
#include "input/ps2_mouse.h"
#include "input/serial_mouse.h"
#include "input/game_port.h"
#include "audio/audio.h"
#include "system/io.h"
#include "system/scheduler.h"
#include "system/system_control.h"
#include "system/serial_ports.h"
#include "system/uart.h"
#include "system/parallel_port.h"
#include "network/ne2000.h"
#include "network/network_port.h"
#include "system/machine_profiles.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "gui_debug_constants.h"
#include "gui_debug_widgets.h"

static void draw_mouse(GeardoxCore* core);
static void draw_joystick(GeardoxCore* core);
static void draw_uart(SerialPorts* ports, int index);
static void draw_parallel_port(GeardoxCore* core, int index);
static void draw_sound_source(Audio* audio, u64 clocks);
static void draw_flag(const char* name, bool on);
static void draw_ne2000_card(NE2000* card, bool present);
static void draw_ne2000_registers(NE2000* card);
static void draw_ne2000_register(const char* name, u8 value, const char* const* flags, u8 errors);
static void draw_ne2000_ring(NE2000* card);
static void draw_ne2000_statistics(NE2000* card, NetworkPort* port);
static void draw_ne2000_count(u32 value, const ImVec4& color);
static void draw_ne2000_frames(NE2000* card);
static void draw_mac(const u8* address, const u8* own);
static const char* get_ethertype_name(u16 type);

void gui_debug_window_mouse_joystick(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(240, 179), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(233, 366), ImGuiCond_FirstUseEver);
    ImGui::Begin("Mouse and Joystick", &config_debug.show_mouse_joystick);

    ImGui::PushFont(gui_default_font);

    GeardoxCore* core = emu_get_core();
    draw_mouse(core);
    ImGui::NewLine();
    draw_joystick(core);

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_serial_ports(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(260, 199), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(244, 446), ImGuiCond_FirstUseEver);
    ImGui::Begin("Serial Ports", &config_debug.show_serial_ports);

    ImGui::PushFont(gui_default_font);

    SerialPorts* ports = emu_get_core()->GetSerialPorts();

    for (int i = 0; i < SERIAL_PORTS; i++)
    {
        if (i > 0)
            ImGui::NewLine();

        draw_uart(ports, i);
    }

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_parallel_port(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(280, 219), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(279, 274), ImGuiCond_FirstUseEver);
    ImGui::Begin("Parallel Port", &config_debug.show_parallel_port);

    ImGui::PushFont(gui_default_font);

    GeardoxCore* core = emu_get_core();

    for (int i = 0; i < PARALLEL_PORT_COUNT; i++)
    {
        if (i > 0)
            ImGui::NewLine();

        draw_parallel_port(core, i);
    }

    draw_sound_source(core->GetAudio(), core->GetScheduler()->GetClocks());

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_network_card(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(300, 239), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(414, 602), ImGuiCond_FirstUseEver);
    ImGui::Begin("Network Card", &config_debug.show_network_card);

    ImGui::PushFont(gui_default_font);

    NE2000* card = emu_get_core()->GetNE2000();
    NetworkPort* port = emu_get_core()->GetNetworkPort();
    bool present = card->IsEnabled();
    float offset = ImGui::GetCursorPosX() + (ImGui::CalcTextSize("0").x * 38.0f) +
        (ImGui::GetStyle().CellPadding.x * 4.0f) + 24.0f;

    ImGui::BeginDisabled(!present);
    draw_ne2000_card(card, present);
    ImGui::NewLine();
    ImGui::TextColored(cyan, "REGISTERS");
    ImGui::SameLine(offset);
    ImGui::TextColored(cyan, "BUFFER RING");
    ImGui::Separator();
    draw_ne2000_registers(card);
    ImGui::SameLine(offset);
    draw_ne2000_ring(card);
    draw_ne2000_statistics(card, port);
    draw_ne2000_frames(card);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_keyboard(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(240, 179), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(266, 364), ImGuiCond_FirstUseEver);
    ImGui::Begin("Keyboard", &config_debug.show_keyboard);

    ImGui::PushFont(gui_default_font);

    I8042* controller = emu_get_core()->GetI8042();
    I8042::I8042_State* state = controller->GetState();
    Keyboard* keyboard = emu_get_core()->GetKeyboard();
    Keyboard::Keyboard_State* keys = keyboard->GetState();
    SystemControl* system_control = emu_get_core()->GetSystemControl();
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;
    u8 command = state->ram[0];
    u8 status = controller->GetStatus();

    ImGui::TextColored(cyan, "8042"); ImGui::Separator();

    if (ImGui::BeginTable("##i8042", 2, flags))
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 10);
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 28);

        ImGui::TableNextRow();
        gui_debug_grid_label("STATUS");
        ImGui::TextColored(white, "$%02X", status); ImGui::SameLine(0.0f, space);
        draw_flag("OBF", (status & 0x01) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("IBF", (status & 0x02) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("SYS", (status & 0x04) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("AUX", (status & 0x20) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("TO", (status & 0x40) != 0);

        ImGui::TableNextRow();
        gui_debug_grid_label("COMMAND");
        ImGui::TextColored(white, "$%02X", command); ImGui::SameLine(0.0f, space);
        draw_flag("IRQ1", (command & k_i8042_keyboard_interrupt) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("IRQ12", (command & k_i8042_aux_interrupt) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("XLAT", (command & k_i8042_translate_enabled) != 0);

        ImGui::TableNextRow();
        gui_debug_grid_label("PORTS");
        draw_flag("KBD", (command & k_i8042_keyboard_disabled) == 0); ImGui::SameLine(0.0f, space);
        draw_flag("AUX", (command & k_i8042_aux_disabled) == 0);

        ImGui::TableNextRow();
        gui_debug_grid_label("OUTPUT");
        ImGui::TextColored(state->output_full ? white : gray, "$%02X", state->output_buffer);
        ImGui::SameLine(0.0f, space);
        ImGui::TextColored(gray, "%s", state->output_aux ? "AUX" : "KBD");

        ImGui::TableNextRow();
        gui_debug_grid_label("PENDING");

        if (state->pending_command != 0)
            ImGui::TextColored(orange, "$%02X", state->pending_command);
        else
            ImGui::TextColored(gray, "--");

        ImGui::TableNextRow();
        gui_debug_grid_label("OUT PORT");
        ImGui::TextColored(white, "$%02X", controller->GetOutputPort());

        ImGui::TableNextRow();
        gui_debug_grid_label("IN PORT");
        ImGui::TextColored(white, "$%02X", k_i8042_input_port);

        ImGui::TableNextRow();
        gui_debug_grid_label("A20");
        draw_flag("GATE", system_control->IsA20Enabled()); ImGui::SameLine(0.0f, space);
        draw_flag("8042", system_control->IsKeyboardA20Enabled()); ImGui::SameLine(0.0f, space);
        draw_flag("92h", (system_control->GetState()->port_92 & 0x02) != 0);

        ImGui::EndTable();
    }

    ImGui::NewLine();
    ImGui::TextColored(cyan, "MF2 KEYBOARD"); ImGui::Separator();

    if (ImGui::BeginTable("##keyboard", 2, flags))
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 10);
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 28);

        ImGui::TableNextRow();
        gui_debug_grid_label("SCANNING");
        draw_flag(keys->self_test_clocks != GDOX_NO_EVENT ? "SELF TEST" : "ON", keys->scanning);

        ImGui::TableNextRow();
        gui_debug_grid_label("SCAN SET");
        ImGui::TextColored(white, "%u", keys->scan_set);

        ImGui::TableNextRow();
        gui_debug_grid_label("LEDS");
        draw_flag("NUM", (keys->leds & 0x02) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("CAPS", (keys->leds & 0x04) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("SCROLL", (keys->leds & 0x01) != 0);

        ImGui::TableNextRow();
        gui_debug_grid_label("TYPEMATIC");
        ImGui::TextColored(white, "%u ms, %.1f/s", keyboard->GetTypematicDelay(),
            1000000.0f / (float)keyboard->GetTypematicPeriod());

        ImGui::TableNextRow();
        gui_debug_grid_label("REPEAT");
        const char* repeat = keys->repeat_key != GDOX_KEY_NONE ? gui_debug_key_name(keys->repeat_key) : NULL;
        ImGui::TextColored(IsValidPointer(repeat) ? orange : gray, "%s", IsValidPointer(repeat) ? repeat : "--");

        ImGui::TableNextRow();
        gui_debug_grid_label("BUFFER");
        ImGui::TextColored(keys->overrun ? yellow : white, "%u/%u%s", keys->buffer_count, KEYBOARD_BUFFER_SIZE,
            keys->overrun ? " OVERRUN" : "");

        for (int i = 0; i < keys->buffer_count; i++)
        {
            if ((i & 7) == 0)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TableNextColumn();
            }
            else
                ImGui::SameLine(0.0f, space);

            ImGui::TextColored(white, "%02X", keys->buffer[(keys->buffer_read + i) & (KEYBOARD_BUFFER_CAPACITY - 1)]);
        }

        ImGui::TableNextRow();
        gui_debug_grid_label("HELD");
        bool held = false;

        for (int i = GDOX_KEY_NONE + 1; i < GDOX_KEY_COUNT; i++)
        {
            const char* name = keys->keys[i] != 0 ? gui_debug_key_name(i) : NULL;

            if (!IsValidPointer(name))
                continue;

            if (held)
                ImGui::SameLine(0.0f, space);

            ImGui::TextColored(green, "%s", name);
            held = true;
        }

        if (!held)
            ImGui::TextColored(gray, "--");

        ImGui::EndTable();
    }

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_mouse(GeardoxCore* core)
{
    u8 type = core->GetMachineConfig().mouse;
    Input::Input_State* input = core->GetInput()->GetState();
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    ImGui::TextColored(cyan, "MOUSE"); ImGui::Separator();

    if (!ImGui::BeginTable("##mouse", 2, flags))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 24);

    ImGui::TableNextRow();
    gui_debug_grid_label("TYPE");
    ImGui::TextColored(type == GDOX_MOUSE_NONE ? gray : orange, "%s", k_mice[type % GDOX_MOUSE_TYPE_COUNT].name);

    ImGui::TableNextRow();
    gui_debug_grid_label("HOST");
    ImGui::TextColored(violet, "X"); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "%+5d", input->mouse_x); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(violet, "Y"); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "%+5d", input->mouse_y);

    ImGui::TableNextRow();
    gui_debug_grid_label("BUTTONS");
    draw_flag("L", (input->mouse_buttons & GDOX_MOUSE_LEFT) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("M", (input->mouse_buttons & GDOX_MOUSE_MIDDLE) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("R", (input->mouse_buttons & GDOX_MOUSE_RIGHT) != 0);

    if (type == GDOX_MOUSE_PS2)
    {
        static const u8 k_resolutions[4] = { 1, 2, 4, 8 };
        PS2Mouse::PS2Mouse_State* state = core->GetPS2Mouse()->GetState();

        ImGui::TableNextRow();
        gui_debug_grid_label("MODE");
        ImGui::TextColored(white, "%s", state->wrap ? "WRAP" : (state->remote ? "REMOTE" : "STREAM"));
        ImGui::SameLine(0.0f, space);
        draw_flag("ON", state->enabled); ImGui::SameLine(0.0f, space);
        draw_flag("2:1", state->scaling); ImGui::SameLine(0.0f, space);
        draw_flag("CLK", state->clock_enabled);

        ImGui::TableNextRow();
        gui_debug_grid_label("RATE");
        ImGui::TextColored(white, "%d/s", state->rate); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(white, "%d/mm", k_resolutions[state->resolution & 3]);

        ImGui::TableNextRow();
        gui_debug_grid_label("COUNTS");
        ImGui::TextColored(violet, "X"); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(white, "%+5d", state->x); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(violet, "Y"); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(white, "%+5d", state->y);

        ImGui::TableNextRow();
        gui_debug_grid_label("QUEUED");

        if (state->reply_count == 0)
            ImGui::TextColored(gray, "--");

        for (int i = 0; i < state->reply_count; i++)
        {
            ImGui::TextColored(white, "%02X", state->reply[i]);

            if (i + 1 < state->reply_count)
                ImGui::SameLine(0.0f, space);
        }
    }
    else if (type == GDOX_MOUSE_SERIAL)
    {
        SerialMouse::SerialMouse_State* state = core->GetSerialPorts()->GetMouse()->GetState();

        ImGui::TableNextRow();
        gui_debug_grid_label("LINE");
        draw_flag("RTS", state->rts); ImGui::SameLine(0.0f, space);
        draw_flag("READY", state->ready);

        ImGui::TableNextRow();
        gui_debug_grid_label("QUEUED");

        if (state->queue_count == 0)
            ImGui::TextColored(gray, "--");

        for (int i = 0; i < state->queue_count; i++)
        {
            ImGui::TextColored(white, "%02X", state->queue[i]);

            if (i + 1 < state->queue_count)
                ImGui::SameLine(0.0f, space);
        }
    }

    ImGui::EndTable();
}

static void draw_joystick(GeardoxCore* core)
{
    static const char* const k_axes[GDOX_JOYSTICK_AXIS_COUNT] = { "A-X", "A-Y", "B-X", "B-Y" };
    Input* input = core->GetInput();
    GamePort* port = core->GetGamePort();
    GamePort::GamePort_State* state = port->GetState();
    const GDOX_Joystick_State& joystick = input->GetJoystickState();
    GDOX_Joystick_Type type = input->GetJoystickType();
    u64 clocks = core->GetScheduler()->GetClocks();
    u8 value = port->Peek(clocks);
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    ImGui::TextColored(cyan, "JOYSTICK $201"); ImGui::Separator();

    if (!ImGui::BeginTable("##joystick", 2, flags))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 24);

    ImGui::TableNextRow();
    gui_debug_grid_label("TYPE");
    ImGui::TextColored(type == GDOX_JOYSTICK_NONE ? gray : orange, "%s", k_joysticks[type % GDOX_JOYSTICK_TYPE_COUNT].name);

    ImGui::TableNextRow();
    gui_debug_grid_label("PORT");
    ImGui::TextColored(white, "$%02X", value);

    for (int i = 0; i < GDOX_JOYSTICK_AXIS_COUNT; i++)
    {
        u64 end = state->pulse_end[i];

        ImGui::TableNextRow();
        gui_debug_grid_label(k_axes[i]);
        ImGui::TextColored(white, "%+6d", joystick.axes[i]); ImGui::SameLine(0.0f, space);

        if (end == GDOX_NO_EVENT)
            ImGui::TextColored(gray, "OPEN");
        else if (end == 0)
            ImGui::TextColored(gray, "--");
        else
            ImGui::TextColored(white, "%4u us", (u32)(((end - state->fire_clocks) * 1000000) / GDOX_MACHINE_CLOCK_RATE));
    }

    ImGui::TableNextRow();
    gui_debug_grid_label("BUTTONS");
    draw_flag("1", (joystick.buttons & GDOX_JOYSTICK_BUTTON_1) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("2", (joystick.buttons & GDOX_JOYSTICK_BUTTON_2) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("3", (joystick.buttons & GDOX_JOYSTICK_BUTTON_3) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("4", (joystick.buttons & GDOX_JOYSTICK_BUTTON_4) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("HAT");
    draw_flag("UP", (joystick.hat & GDOX_JOYSTICK_HAT_UP) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("DOWN", (joystick.hat & GDOX_JOYSTICK_HAT_DOWN) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("LEFT", (joystick.hat & GDOX_JOYSTICK_HAT_LEFT) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("RIGHT", (joystick.hat & GDOX_JOYSTICK_HAT_RIGHT) != 0);

    ImGui::EndTable();
}

static void draw_parallel_port(GeardoxCore* core, int index)
{
    ParallelPort* port = core->GetParallelPort();
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;
    char table_id[32];
    u16 base = k_parallel_port_bases[index];
    bool present = port->Decodes(base);
    bool sound_source = index == 0 && core->GetAudio()->HasDSS();
    u8 status = k_parallel_port_status_empty;
    u8 control = port->Read(base + 2);

    if (present)
        core->GetIO()->Peek(base + 1, core->GetScheduler()->GetClocks(), status);

    ImGui::BeginDisabled(!present);

    int number = index == 0 && port->Decodes(k_parallel_port_bases[1]) ? 2 : 1;
    ImGui::TextColored(cyan, "LPT%d $%03X%s", number, base, index == 0 ? "" : " HERCULES"); ImGui::Separator();
    snprintf(table_id, sizeof(table_id), "##lpt_%d", index);

    if (ImGui::BeginTable(table_id, 2, flags))
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 26);

        ImGui::TableNextRow();
        gui_debug_grid_label("DATA");
        ImGui::TextColored(white, "$%02X", port->GetState()->ports[index].data);

        ImGui::TableNextRow();
        gui_debug_grid_label("STATUS");
        ImGui::TextColored(white, "$%02X", status); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(gray, sound_source ? "SOUND SOURCE" : "NOTHING ATTACHED");

        ImGui::TableNextRow();
        gui_debug_grid_label("CONTROL");
        ImGui::TextColored(white, "$%02X", control); ImGui::SameLine(0.0f, space);
        draw_flag("STB", (control & 0x01) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("AFD", (control & 0x02) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("INIT", (control & 0x04) == 0); ImGui::SameLine(0.0f, space);
        draw_flag("SEL", (control & 0x08) != 0); ImGui::SameLine(0.0f, space);
        draw_flag("IRQ", (control & 0x10) != 0);

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
}

static void draw_uart(SerialPorts* ports, int index)
{
    UART* uart = ports->GetUART(index);
    UART::UART_State* state = uart->GetState();
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;
    char table_id[32];
    u8 lsr = uart->GetLineStatus();
    u8 iir = uart->GetInterruptIdentification();
    u32 divisor = uart->GetDivisor();
    bool mouse = (index == 0) && ports->IsMouseAttached();

    ImGui::TextColored(cyan, "COM%d $%03X IRQ %d", index + 1, k_serial_ports_base[index], k_serial_ports_irq[index]);
    ImGui::Separator();
    snprintf(table_id, sizeof(table_id), "##uart_%d", index);

    if (!ImGui::BeginTable(table_id, 2, flags))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 28);

    ImGui::TableNextRow();
    gui_debug_grid_label("DEVICE");
    ImGui::TextColored(mouse ? orange : gray, "%s", mouse ? "SERIAL MOUSE" : "NOTHING ATTACHED");

    ImGui::TableNextRow();
    gui_debug_grid_label("LINE");
    ImGui::TextColored(white, "%u bps", k_uart_clock / (16 * divisor)); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "%d%c%s", 5 + (state->lcr & 0x03), (state->lcr & 0x08) == 0 ? 'N' :
        ((state->lcr & 0x10) != 0 ? 'E' : 'O'), (state->lcr & 0x04) != 0 ? "2" : "1");

    ImGui::TableNextRow();
    gui_debug_grid_label("IER");
    ImGui::TextColored(white, "$%02X", state->ier); ImGui::SameLine(0.0f, space);
    draw_flag("RDA", (state->ier & 0x01) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("THRE", (state->ier & 0x02) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("LS", (state->ier & 0x04) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("MS", (state->ier & 0x08) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("IIR");
    ImGui::TextColored(white, "$%02X", iir); ImGui::SameLine(0.0f, space);
    draw_flag("IRQ", ports->GetIRQ(index));

    ImGui::TableNextRow();
    gui_debug_grid_label("FCR");
    ImGui::TextColored(white, "$%02X", state->fcr); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(gray, "RX %2d TX %2d", state->rx_count, state->tx_count);

    ImGui::TableNextRow();
    gui_debug_grid_label("LCR");
    ImGui::TextColored(white, "$%02X", state->lcr); ImGui::SameLine(0.0f, space);
    draw_flag("DLAB", (state->lcr & 0x80) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("MCR");
    ImGui::TextColored(white, "$%02X", state->mcr); ImGui::SameLine(0.0f, space);
    draw_flag("DTR", (state->mcr & k_uart_dtr) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("RTS", (state->mcr & k_uart_rts) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("OUT2", (state->mcr & k_uart_out2) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("LOOP", (state->mcr & k_uart_loopback) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("LSR");
    ImGui::TextColored(white, "$%02X", lsr); ImGui::SameLine(0.0f, space);
    draw_flag("DR", (lsr & 0x01) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("OE", (lsr & 0x02) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("FE", (lsr & 0x08) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("THRE", (lsr & 0x20) != 0); ImGui::SameLine(0.0f, space);
    draw_flag("TEMT", (lsr & 0x40) != 0);

    ImGui::TableNextRow();
    gui_debug_grid_label("MSR");
    ImGui::TextColored(white, "$%02X", state->msr);

    ImGui::TableNextRow();
    gui_debug_grid_label("SCR");
    ImGui::TextColored(white, "$%02X", state->scr);

    ImGui::EndTable();
}

static void draw_sound_source(Audio* audio, u64 clocks)
{
    bool present = audio->HasDSS();
    ICS2001 device = audio->PeekDSS(clocks);
    ICS2001::ICS2001_State* state = device.GetState();
    float character = ImGui::CalcTextSize("0").x;
    float space = ImGui::CalcTextSize(" ").x;

    ImGui::BeginDisabled(!present);
    ImGui::NewLine();
    ImGui::TextColored(cyan, "DISNEY SOUND SOURCE"); ImGui::Separator();

    if (ImGui::BeginTable("##dss", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 26);

        ImGui::TableNextRow();
        gui_debug_grid_label("FIFO");

        if (present)
            ImGui::TextColored(white, "%2u/%d", state->fifo_count, ICS2001_FIFO_SIZE);
        else
            ImGui::TextColored(gray, "--/--");

        ImGui::SameLine(0.0f, space * 2.0f);
        draw_flag("POWER", present && state->running); ImGui::SameLine(0.0f, space);
        draw_flag("FULL", present && (state->fifo_count == ICS2001_FIFO_SIZE));

        ImGui::TableNextRow();
        gui_debug_grid_label("DAC");

        if (present)
            ImGui::TextColored(white, "$%02X", state->dac);
        else
            ImGui::TextColored(gray, "--");

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
}

static void draw_flag(const char* name, bool on)
{
    ImGui::TextColored(on ? green : gray, "%s", name);
}

static void draw_ne2000_card(NE2000* card, bool present)
{
    static const int k_widths[4] = { 5, 23, 6, 8 };
    NE2000::NE2000_State* state = card->GetState();
    bool started = ((state->cr & 0x02) != 0) && ((state->cr & 0x01) == 0);
    bool zero = true;

    for (int i = 0; i < 8; i++)
        zero = zero && (state->mar[i] == 0);

    if (present)
        ImGui::TextColored(cyan, "NE2000 AT %03Xh, IRQ %u", card->GetBase(), card->GetIRQ());
    else
        ImGui::TextColored(cyan, "NO NETWORK CARD");

    ImGui::Separator();

    if (!ImGui::BeginTable("##ne2000_card", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(k_widths, 4);

    ImGui::TableNextRow();
    gui_debug_grid_label("MAC");
    draw_mac(card->GetAddress(), card->GetAddress());
    gui_debug_grid_label("STATE");
    ImGui::TextColored(started ? green : gray, "%s", started ? "STARTED" : "STOPPED");

    ImGui::TableNextRow();
    gui_debug_grid_label("PAR");
    draw_mac(state->par, card->GetAddress());
    gui_debug_grid_label("IRQ");
    ImGui::TextColored(state->irq ? yellow : gray, "%s", state->irq ? "ASSERTED" : "CLEAR");

    ImGui::TableNextRow();
    gui_debug_grid_label("MAR");
    ImGui::TextColored(zero ? gray : white, "%02X %02X %02X %02X %02X %02X %02X %02X", state->mar[0], state->mar[1],
        state->mar[2], state->mar[3], state->mar[4], state->mar[5], state->mar[6], state->mar[7]);

    ImGui::EndTable();
}

static void draw_ne2000_registers(NE2000* card)
{
    static const int k_widths[3] = { 3, 3, 32 };
    static const char* const k_cr[8] = { "STP", "STA", "TXP", NULL, NULL, NULL, NULL, NULL };
    static const char* const k_isr[8] = { "PRX", "PTX", "RXE", "TXE", "OVW", "CNT", "RDC", "RST" };
    static const char* const k_imr[8] = { "PRX", "PTX", "RXE", "TXE", "OVW", "CNT", "RDC", NULL };
    static const char* const k_dcr[8] = { "WTS", "BOS", "LAS", "LS", "ARM", NULL, NULL, NULL };
    static const char* const k_tcr[8] = { "CRC", NULL, NULL, "ATD", "OFST", NULL, NULL, NULL };
    static const char* const k_tsr[8] = { "PTX", NULL, "COL", "ABT", "CRS", "FU", "CDH", "OWC" };
    static const char* const k_rcr[8] = { "SEP", "AR", "AB", "AM", "PRO", "MON", NULL, NULL };
    static const char* const k_rsr[8] = { "PRX", "CRC", "FAE", "FO", "MPA", "PHY", "DIS", "DFR" };
    static const char* const k_remote[8] = { "--", "READ", "WRITE", "SEND", "ABORT", "ABORT", "ABORT", "ABORT" };
    NE2000::NE2000_State* state = card->GetState();
    float space = ImGui::CalcTextSize(" ").x;
    u8 loopback = (state->tcr >> 1) & 0x03;

    if (!ImGui::BeginTable("##ne2000_registers", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(k_widths, 3);

    draw_ne2000_register("CR", state->cr, k_cr, 0x00);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(blue, "%s", k_remote[(state->cr >> 3) & 0x07]);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "PAGE %u", state->cr >> 6);
    draw_ne2000_register("ISR", state->isr, k_isr, 0x1C);
    draw_ne2000_register("IMR", state->imr, k_imr, 0x00);
    draw_ne2000_register("DCR", state->dcr, k_dcr, 0x00);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "FT%u", (state->dcr >> 5) & 0x03);
    draw_ne2000_register("TCR", state->tcr, k_tcr, 0x00);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(loopback != 0 ? yellow : gray, "LOOPBACK %u", loopback);
    draw_ne2000_register("TSR", state->tsr, k_tsr, 0xFC);
    draw_ne2000_register("RCR", state->rcr, k_rcr, 0x00);
    draw_ne2000_register("RSR", state->rsr, k_rsr, 0x1E);

    ImGui::EndTable();
}

static void draw_ne2000_register(const char* name, u8 value, const char* const* flags, u8 errors)
{
    float space = ImGui::CalcTextSize(" ").x;
    bool first = true;

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored(violet, "%s", name);
    ImGui::TableNextColumn();
    ImGui::TextColored(white, "$%02X", value);
    ImGui::TableNextColumn();

    for (int bit = 0; bit < 8; bit++)
    {
        if (!IsValidPointer(flags[bit]))
            continue;

        if (!first)
            ImGui::SameLine(0.0f, space);

        bool on = (value & (1 << bit)) != 0;
        ImGui::TextColored(!on ? gray : (errors & (1 << bit)) != 0 ? orange : green, "%s", flags[bit]);
        first = false;
    }
}

static void draw_ne2000_ring(NE2000* card)
{
    static const int k_widths[2] = { 6, 9 };
    NE2000::NE2000_State* state = card->GetState();
    int size = state->pstop > state->pstart ? state->pstop - state->pstart : 0;
    int used = size > 0 ? (((int)state->curr - (int)state->bnry) % size + size) % size : 0;

    if (!ImGui::BeginTable("##ne2000_ring", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(k_widths, 2);

    gui_debug_grid_label("PSTART");
    ImGui::TextColored(white, "$%02X", state->pstart);
    gui_debug_grid_label("PSTOP");
    ImGui::TextColored(white, "$%02X", state->pstop);
    gui_debug_grid_label("BNRY");
    ImGui::TextColored(white, "$%02X", state->bnry);
    gui_debug_grid_label("CURR");
    ImGui::TextColored(white, "$%02X", state->curr);
    gui_debug_grid_label("USED");

    if (size > 0)
        ImGui::TextColored(used != 0 ? yellow : gray, "%d/%d", used, size);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("TPSR");
    ImGui::TextColored(white, "$%02X", state->tpsr);
    gui_debug_grid_label("TBCR");
    ImGui::TextColored(white, "$%04X", state->tbcr);
    gui_debug_grid_label("RSAR");
    ImGui::TextColored(white, "$%04X", state->rsar);
    gui_debug_grid_label("RBCR");
    ImGui::TextColored(white, "$%04X", state->rbcr);
    gui_debug_grid_label("CLDA");
    ImGui::TextColored(white, "$%04X", state->clda);

    ImGui::EndTable();
}

static void draw_ne2000_statistics(NE2000* card, NetworkPort* port)
{
    static const int k_widths[6] = { 10, 8, 10, 8, 10, 8 };
    const NE2000::NE2000_Counters* counters = card->GetCounters();
    const NetworkPort::NetworkPort_Stats* stats = port->GetStats();
    const u8* cntr = card->GetState()->cntr;

    ImGui::NewLine(); ImGui::TextColored(cyan, "STATISTICS"); ImGui::Separator();

    if (!ImGui::BeginTable("##ne2000_statistics", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(k_widths, 6);

    ImGui::TableNextRow();
    gui_debug_grid_label("SENT");
    draw_ne2000_count(counters->sent, white);
    gui_debug_grid_label("RECEIVED");
    draw_ne2000_count(counters->received, white);
    gui_debug_grid_label("FILTERED");
    draw_ne2000_count(counters->filtered, white);

    ImGui::TableNextRow();
    gui_debug_grid_label("RUNTS");
    draw_ne2000_count(counters->runts, red);
    gui_debug_grid_label("RING FULL");
    draw_ne2000_count(counters->overflows, red);
    gui_debug_grid_label("QUEUE DROP");
    draw_ne2000_count(stats->dropped_received, red);

    ImGui::TableNextRow();
    gui_debug_grid_label("ALIGN ERR");
    draw_ne2000_count(cntr[0], red);
    gui_debug_grid_label("CRC ERR");
    draw_ne2000_count(cntr[1], red);
    gui_debug_grid_label("MISSED");
    draw_ne2000_count(cntr[2], red);

    ImGui::TableNextRow();
    gui_debug_grid_label("QUEUED IN");
    draw_ne2000_count((u32)port->GetReceivedCount(), yellow);
    gui_debug_grid_label("QUEUED OUT");
    draw_ne2000_count((u32)port->GetSentCount(), yellow);

    ImGui::EndTable();
}

static void draw_ne2000_count(u32 value, const ImVec4& color)
{
    ImGui::TextColored(value != 0 ? color : gray, "%u", value);
}

static void draw_ne2000_frames(NE2000* card)
{
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
    float character = ImGui::CalcTextSize("0").x;
    int count = 0;
    int next = 0;
    const NE2000::NE2000_Frame* history = card->GetHistory(&count, &next);

    ImGui::NewLine(); ImGui::TextColored(cyan, "LAST FRAMES"); ImGui::Separator();

    if (!ImGui::BeginTable("##ne2000_frames", 5, flags))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 2);
    ImGui::TableSetupColumn("LEN", ImGuiTableColumnFlags_WidthFixed, character * 4);
    ImGui::TableSetupColumn("TYPE", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("SOURCE", ImGuiTableColumnFlags_WidthFixed, character * 17);
    ImGui::TableSetupColumn("DESTINATION", ImGuiTableColumnFlags_WidthFixed, character * 17);
    ImGui::TableHeadersRow();

    for (int i = 0; i < count; i++)
    {
        const NE2000::NE2000_Frame& frame = history[(next - 1 - i + NE2000_HISTORY) % NE2000_HISTORY];

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(frame.sent ? orange : green, "%s", frame.sent ? "TX" : "RX");
        ImGui::TableNextColumn();
        ImGui::TextColored(white, "%u", frame.length);
        ImGui::TableNextColumn();

        if (frame.length >= 14)
            ImGui::TextColored(violet, "%04X %s", frame.type, get_ethertype_name(frame.type));
        else
            ImGui::TextColored(gray, "--");

        ImGui::TableNextColumn();
        draw_mac(frame.source, card->GetAddress());
        ImGui::TableNextColumn();
        draw_mac(frame.destination, card->GetAddress());
    }

    ImGui::EndTable();
}

static void draw_mac(const u8* address, const u8* own)
{
    static const u8 k_broadcast[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    char text[18];
    hex_encode(address, 6, text, sizeof(text), true, ':');

    if (memcmp(address, k_broadcast, 6) == 0)
        ImGui::TextColored(yellow, "%s", text);
    else if (memcmp(address, own, 6) == 0)
        ImGui::TextColored(white, "%s", text);
    else
        ImGui::TextColored(blue, "%s", text);
}

static const char* get_ethertype_name(u16 type)
{
    if (type <= 0x05DC)
        return "802.3";

    switch (type)
    {
        case 0x0800:
            return "IP";
        case 0x0806:
            return "ARP";
        case 0x8137:
            return "IPX";
        case 0x86DD:
            return "IPV6";
        default:
            return "";
    }
}
