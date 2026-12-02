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

#define GUI_DEBUG_IDE_IMPORT
#include "gui_debug_ide.h"

#include "imgui.h"
#include "geardox.h"
#include "drive/ide_controller.h"
#include "drive/ide_cdrom.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "gui_debug_constants.h"
#include "gui_debug_widgets.h"

static const char* const k_error_bits[8] = { NULL, NULL, "ABRT", NULL, "IDNF", NULL, "UNC", NULL };
static const char* const k_atapi_error_bits[8] = { "ILI", "EOM", "ABRT", "MCR", NULL, NULL, NULL, NULL };
static const char* const k_atapi_reason_bits[8] = { "COD", "IO", NULL, NULL, NULL, NULL, NULL, NULL };
static const int k_ide_rows = 14;
static const char* const k_ide_row_names[k_ide_rows] =
{
    "DEVICE", "STATUS 1X7", "ERROR 1X1", "CONTROL 3X6", "COUNT 1X2", "SECTOR 1X3", "CYL 1X4", "HEAD 1X6",
    "COMMAND 1X7", "PACKET", "PHASE", "DATA", "LEFT", "LINES"
};

static void draw_ide_cell(int channel, int row);
static void draw_ide_register(u8 value, const char* const* names, bool present);
static void draw_ide_disk_row(int id);

void gui_debug_window_ide(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(289, 243), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(490, 310), ImGuiCond_FirstUseEver);
    ImGui::Begin("IDE", &config_debug.show_ide);

    ImGui::PushFont(gui_default_font);

    ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    if (ImGui::BeginTable("##ide_channels", 3, flags))
    {
        float character = ImGui::CalcTextSize("0").x;

        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 11);
        ImGui::TableSetupColumn("PRIMARY 1F0", ImGuiTableColumnFlags_WidthFixed, character * 26);
        ImGui::TableSetupColumn("SECONDARY 170", ImGuiTableColumnFlags_WidthFixed, character * 26);
        ImGui::TableHeadersRow();

        for (int row = 0; row < k_ide_rows; row++)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(violet, "%s", k_ide_row_names[row]);

            for (int channel = 0; channel < IDE_CHANNELS; channel++)
            {
                ImGui::TableNextColumn();
                draw_ide_cell(channel, row);
            }
        }

        ImGui::EndTable();
    }

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_ide_disks(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(130, 110), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520, 130), ImGuiCond_FirstUseEver);
    ImGui::Begin("IDE Disks", &config_debug.show_ide_disks);

    ImGui::PushFont(gui_default_font);

    ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit |
        ImGuiTableFlags_NoHostExtendX;

    if (ImGui::BeginTable("##ide_disks", 8, flags))
    {
        float character = ImGui::CalcTextSize("0").x;

        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, character * 2);
        ImGui::TableSetupColumn("IMAGE", ImGuiTableColumnFlags_WidthFixed, character * 16);
        ImGui::TableSetupColumn("BLOCKS", ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableSetupColumn("WP", ImGuiTableColumnFlags_WidthFixed, character * 3);
        ImGui::TableSetupColumn("GEOMETRY", ImGuiTableColumnFlags_WidthFixed, character * 11);
        ImGui::TableSetupColumn("BIOS", ImGuiTableColumnFlags_WidthFixed, character * 4);
        ImGui::TableSetupColumn("MULTI", ImGuiTableColumnFlags_WidthFixed, character * 5);
        ImGui::TableSetupColumn("HEAD", ImGuiTableColumnFlags_WidthFixed, character * 5);
        ImGui::TableHeadersRow();

        for (int id = 0; id < IDE_DISKS; id++)
            draw_ide_disk_row(id);

        ImGui::EndTable();
    }

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_ide_cell(int channel, int row)
{
    IdeController* ide = emu_get_core()->GetIDE();
    IdeController::IdeController_State* state = ide->GetState();
    int selected = (channel * IDE_CHANNEL_DISKS) + state->selected[channel];
    IdeDisk::IdeDisk_State* disk = ide->GetDisk(selected)->GetState();
    IdeCdRom* cdrom = ide->GetCdRom();
    IdeCdRom::IdeCdRom_State* atapi = cdrom->GetState();
    bool present = ide->Decodes(channel == 0 ? 0x01F0 : 0x0170);
    bool is_cdrom = selected == ide->GetCdRomSlot();
    bool attached = is_cdrom ? cdrom->IsAttached() : ide->GetDisk(selected)->IsAttached();
    float space = ImGui::CalcTextSize(" ").x;

    if (!attached && (row != 0) && (row != 3) && (row != 13))
    {
        ImGui::TextColored(gray, "--");
        return;
    }

    switch (row)
    {
        case 0:
            ImGui::TextColored(attached ? orange : gray, "ID %d %s", selected, (selected & 1) != 0 ? "SLAVE" : "MASTER");
            ImGui::SameLine(0.0f, space);
            ImGui::TextColored(attached ? brown : gray, "%s", !attached ? "NONE" : is_cdrom ? "CD-ROM" : "DISK");
            break;
        case 1:
            draw_ide_register(is_cdrom ? atapi->status : disk->status, k_debug_ide_status_bits, true);
            break;
        case 2:
            draw_ide_register(is_cdrom ? atapi->error : disk->error, is_cdrom ? k_atapi_error_bits : k_error_bits, true);

            if (is_cdrom)
            {
                ImGui::SameLine(0.0f, space);
                ImGui::TextColored(atapi->error >> 4 != 0 ? orange : gray, "KEY %X", atapi->error >> 4);
            }

            break;
        case 3:
            draw_ide_register(state->control[channel], k_debug_ide_control_bits, present);
            break;
        case 4:
            if (is_cdrom)
                draw_ide_register(atapi->reason, k_atapi_reason_bits, true);
            else
                ImGui::TextColored(white, "$%02X", disk->sector_count);

            break;
        case 5:
            ImGui::TextColored(white, "$%02X", is_cdrom ? atapi->sector_number : disk->sector_number);
            break;
        case 6:
            if (is_cdrom)
            {
                ImGui::TextColored(white, "$%02X%02X", atapi->byte_count_high, atapi->byte_count_low);
                ImGui::SameLine(0.0f, space);
                ImGui::TextColored(gray, "BYTES");
            }
            else
                ImGui::TextColored(white, "$%02X%02X", disk->cylinder_high, disk->cylinder_low);

            break;
        case 7:
            ImGui::TextColored(white, "$%02X", is_cdrom ? atapi->device_head : disk->device_head);
            break;
        case 8:
            if (is_cdrom)
                ImGui::TextColored(white, "$%02X %s", atapi->command, GetCdRomAtaName(atapi->command));
            else
                ImGui::TextColored(white, "$%02X %s", disk->command, gui_debug_ide_command_name(disk->command));

            break;
        case 9:
            if (is_cdrom)
                ImGui::TextColored(white, "$%02X %s", atapi->packet[0], GetCdRomPacketName(atapi->packet[0]));
            else
                ImGui::TextColored(gray, "--");

            break;
        case 10:
            if (is_cdrom)
                ImGui::TextColored(blue, "%s", k_debug_cdrom_phase_names[atapi->phase % IDE_CDROM_PHASE_COUNT]);
            else
                ImGui::TextColored(blue, "%s", k_debug_ide_phase_names[disk->phase % IDE_PHASE_COUNT]);

            break;
        case 11:
            ImGui::TextColored(white, "%u / %u BYTES", is_cdrom ? atapi->position : disk->position,
                is_cdrom ? atapi->length : disk->length);
            break;
        case 12:
            ImGui::TextColored(white, "%u SECTORS", is_cdrom ? atapi->remaining : disk->remaining);
            break;
        default:
        {
            u8 status = is_cdrom ? cdrom->GetStatus() : disk->status;
            ImGui::TextColored(attached && (status & k_ide_status_drq) != 0 ? green : gray, "DRQ");
            ImGui::SameLine(0.0f, space);
            ImGui::TextColored(ide->IsInterruptOut(channel) ? yellow : gray, "IRQ%d", k_ide_irq[channel]);
            break;
        }
    }
}

static void draw_ide_register(u8 value, const char* const* names, bool present)
{
    float space = ImGui::CalcTextSize(" ").x;

    if (!present)
    {
        ImGui::TextColored(gray, "--");
        return;
    }

    ImGui::TextColored(white, "$%02X", value);

    for (int bit = 7; bit >= 0; bit--)
    {
        if (!IsValidPointer(names[bit]))
            continue;

        ImGui::SameLine(0.0f, space);
        ImGui::TextColored(IS_SET_BIT(value, bit) ? green : gray, "%s", names[bit]);
    }
}

static void draw_ide_disk_row(int id)
{
    IdeController* ide = emu_get_core()->GetIDE();
    IdeDisk* disk = ide->GetDisk(id);
    IdeDisk::IdeDisk_State* state = disk->GetState();
    HardDiskImage* image = disk->GetImage();
    bool is_cdrom = id == ide->GetCdRomSlot();
    bool attached = !is_cdrom && disk->IsAttached();

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored(orange, "%d", id);

    ImGui::TableNextColumn();

    if (attached)
    {
        ImGui::TextColored(white, "%.16s", image->GetFileName());

        gui_debug_tooltip(image->GetPath());
    }
    else if (is_cdrom)
        ImGui::TextColored(brown, "CD-ROM");
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(white, "%u", image->GetBlocks());
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(image->IsWriteProtected() ? orange : gray, "%s", image->IsWriteProtected() ? "YES" : "NO");
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(white, "%u/%u/%u", state->cylinders, state->heads, state->sectors);
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(brown, "%s", disk->GetTranslation() != 0 ? "LBA" : "NONE");
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(state->multiple != 0 ? white : gray, "%u", state->multiple);
    else
        ImGui::TextColored(gray, "--");

    ImGui::TableNextColumn();

    if (attached)
        ImGui::TextColored(white, "%u", state->head_cylinder);
    else
        ImGui::TextColored(gray, "--");
}
