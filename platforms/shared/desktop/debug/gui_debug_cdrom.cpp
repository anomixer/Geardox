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

#define GUI_DEBUG_CDROM_IMPORT
#include "gui_debug_cdrom.h"

#include "imgui.h"
#include "geardox.h"
#include "cdrom/cdrom_audio.h"
#include "cdrom/cdrom_media.h"
#include "drive/ide_cdrom.h"
#include "drive/ide_controller.h"
#include "system/scheduler.h"
#include "system/machine_profiles.h"
#include "gui_debug_constants.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "gui_debug_widgets.h"

static void draw_drive_flag(const char* label, bool value, const char* on, const char* off, const ImVec4& color);
static void draw_drive_state(GeardoxCore* core, IdeCdRom* drive);
static void draw_drive_titles(const char* left, const char* right, float offset);
static void draw_drive_head(GeardoxCore* core, IdeCdRom* drive);
static void draw_drive_audio_page(IdeCdRom* drive);
static void draw_drive_packet(IdeCdRom* drive);
static void draw_drive_sense(IdeCdRom* drive);
static void draw_drive_audio(GeardoxCore* core, IdeCdRom* drive);

void gui_debug_window_cdrom_toc(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(248, 176), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(560, 420), ImGuiCond_FirstUseEver);
    ImGui::Begin("CD-ROM TOC", &config_debug.show_cdrom_toc);

    ImGui::PushFont(gui_default_font);

    GeardoxCore* core = emu_get_core();
    CdRomMedia* media = core->GetCDROMMedia();
    static const std::vector<CdRomImage::Track> k_no_tracks;
    bool ready = !emu_is_media_loading() && media->IsReady();
    const std::vector<CdRomImage::Track>& tracks = ready ? media->GetTracks() : k_no_tracks;
    size_t track_count = ready ? tracks.size() : 0;
    s32 current_track = ready ? media->FindTrackFromLBA(gui_debug_cdrom_head(), true) : -1;
    int audio_tracks = 0;
    GDOX_CdRomMSF length = { 0, 0, 0 };
    u32 sectors = 0;

    if (ready)
    {
        length = media->GetCdRomLength();
        sectors = media->GetSectorCount();
    }

    for (size_t i = 0; i < track_count; i++)
        audio_tracks += tracks[i].type == GDOX_CDROM_AUDIO_TRACK ? 1 : 0;

    ImGui::BeginDisabled(!ready);

    ImGui::TextColored(violet, "MEDIA   "); ImGui::SameLine();

    if (ready)
        ImGui::TextColored(white, "%s", media->GetFileName());
    else
        ImGui::TextColored(gray, "NO DISC");

    ImGui::TextColored(violet, "TRACKS  "); ImGui::SameLine();
    ImGui::TextColored(white, "%d", (int)track_count); ImGui::SameLine();
    ImGui::TextColored(green, " (AUDIO %d)", audio_tracks); ImGui::SameLine();
    ImGui::TextColored(yellow, " (DATA %d)", (int)track_count - audio_tracks);
    ImGui::TextColored(violet, "LENGTH  "); ImGui::SameLine();
    ImGui::TextColored(white, "%02u:%02u:%02u", length.minutes, length.seconds, length.frames); ImGui::SameLine();
    ImGui::TextColored(violet, "  SECTORS"); ImGui::SameLine();
    ImGui::TextColored(white, "%u", sectors);
    ImGui::Separator();

    ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersV | ImGuiTableFlags_SizingFixedFit;

    if (ImGui::BeginTable("##cdrom_toc", 9, flags))
    {
        static const char* const k_names[9] =
        {
            "#", "TYPE", "START MSF", "END MSF", "LENGTH", "START LBA", "END LBA", "SECTORS", "PREGAP"
        };
        static const int k_widths[9] = { 2, 10, 9, 8, 8, 9, 7, 7, 6 };
        float character = ImGui::CalcTextSize("0").x;

        ImGui::TableSetupScrollFreeze(0, 1);

        for (int i = 0; i < 9; i++)
            ImGui::TableSetupColumn(k_names[i], ImGuiTableColumnFlags_WidthFixed, character * k_widths[i]);

        ImGui::TableHeadersRow();

        for (size_t i = 0; i < track_count; i++)
        {
            const CdRomImage::Track& track = tracks[i];
            GDOX_CdRomMSF start;
            GDOX_CdRomMSF end;
            GDOX_CdRomMSF duration;
            LbaToMsf(track.start_lba + 150, &start);
            LbaToMsf(track.end_lba + 150, &end);
            LbaToMsf(track.sector_count, &duration);
            bool current = (s32)i == current_track;

            ImGui::TableNextRow();

            if (current)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(dark_blue));

            ImGui::TableNextColumn();
            ImGui::TextColored(current ? orange : white, "%02d", (int)i + 1);
            ImGui::TableNextColumn();
            ImGui::TextColored(track.type == GDOX_CDROM_AUDIO_TRACK ? green : yellow, "%s", TrackTypeName(track.type));
            ImGui::TableNextColumn();
            ImGui::Text("%02u:%02u:%02u", start.minutes, start.seconds, start.frames);
            ImGui::TableNextColumn();
            ImGui::Text("%02u:%02u:%02u", end.minutes, end.seconds, end.frames);
            ImGui::TableNextColumn();
            ImGui::Text("%02u:%02u:%02u", duration.minutes, duration.seconds, duration.frames);
            ImGui::TableNextColumn();
            ImGui::Text("%u", track.start_lba);
            ImGui::TableNextColumn();
            ImGui::Text("%u", track.end_lba);
            ImGui::TableNextColumn();
            ImGui::Text("%u", track.sector_count);
            ImGui::TableNextColumn();

            if (track.has_lead_in)
                ImGui::Text("%u", track.start_lba - track.lead_in_lba);
            else
                ImGui::TextColored(gray, "--");
        }

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cdrom_drive(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(210, 190), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(510, 450), ImGuiCond_FirstUseEver);
    ImGui::Begin("CD-ROM Drive", &config_debug.show_cdrom_drive);

    ImGui::PushFont(gui_default_font);

    GeardoxCore* core = emu_get_core();
    IdeCdRom* drive = core->GetCDROM();

    if (!IsValidPointer(drive))
    {
        ImGui::PopFont();
        ImGui::End();
        ImGui::PopStyleVar();
        return;
    }

    float offset = ImGui::GetCursorPosX() + (ImGui::CalcTextSize("0").x * 35.0f) + 24.0f;

    ImGui::BeginDisabled(!drive->IsAttached());
    draw_drive_state(core, drive);
    draw_drive_titles("HEAD", "AUDIO PAGE 0Eh", offset);
    draw_drive_head(core, drive);
    ImGui::SameLine(offset);
    draw_drive_audio_page(drive);
    draw_drive_titles("LAST PACKET", "SENSE", offset);
    draw_drive_packet(drive);
    ImGui::SameLine(offset);
    draw_drive_sense(drive);
    draw_drive_audio(core, drive);
    ImGui::EndDisabled();

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_drive_state(GeardoxCore* core, IdeCdRom* drive)
{
    static const int widths[6] = { 9, 16, 5, 6, 7, 11 };
    IdeCdRom::IdeCdRom_State* state = drive->GetState();
    bool has_disc = drive->IsAttached() && !emu_is_media_loading() && drive->HasDisc();
    bool ready = has_disc && drive->IsReady(core->GetScheduler()->GetClocks());
    int position = core->GetIDE()->GetCdRomSlot() + 1;

    ImGui::TextColored(cyan, "%s", drive->IsAttached() ? "DRIVE" : "NO CD-ROM DRIVE");
    ImGui::Separator();

    if (!ImGui::BeginTable("##cdrom_drive", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(widths, 6);

    ImGui::TableNextRow();
    gui_debug_grid_label("POSITION");
    ImGui::TextColored(orange, "%s", k_cdrom_positions[CLAMP(position, 0, GDOX_CDROM_POSITION_COUNT - 1)].name);
    gui_debug_grid_label("SPEED");
    ImGui::TextColored(white, "%dx", drive->GetSpeed());
    gui_debug_grid_label("STATE");

    if (state->tray_open || !has_disc)
        ImGui::TextColored(gray, "NOT READY");
    else if (ready)
        ImGui::TextColored(green, "READY");
    else
        ImGui::TextColored(yellow, "SPINNING UP");

    ImGui::TableNextRow();
    gui_debug_grid_label("ATTENTION");

    if (state->unit_attention != 0)
        ImGui::TextColored(yellow, "PENDING 06/%02X/00", state->unit_attention);
    else
        ImGui::TextColored(gray, "NONE");

    draw_drive_flag("TRAY", state->tray_open, "OPEN", "CLOSED", orange);
    draw_drive_flag("DISC", has_disc, "PRESENT", "NONE", green);

    ImGui::TableNextRow();
    gui_debug_grid_label("BUSY");
    ImGui::TextColored(drive->IsBusy() ? blue : gray, "%s", drive->IsBusy() ?
        k_debug_cdrom_phase_names[state->phase % IDE_CDROM_PHASE_COUNT] : "IDLE");
    draw_drive_flag("MOTOR", state->motor_on, "ON", "OFF", green);
    draw_drive_flag("PREVENT", state->prevent, "LOCKED", "ALLOWED", orange);

    ImGui::EndTable();
}

static void draw_drive_titles(const char* left, const char* right, float offset)
{
    ImGui::NewLine();
    ImGui::TextColored(cyan, "%s", left);
    ImGui::SameLine(offset);
    ImGui::TextColored(cyan, "%s", right);
    ImGui::Separator();
}

static void draw_drive_head(GeardoxCore* core, IdeCdRom* drive)
{
    IdeCdRom::IdeCdRom_State* state = drive->GetState();
    bool has_disc = drive->IsAttached() && !emu_is_media_loading() && drive->HasDisc();
    bool ahead = has_disc && (state->ahead_end > state->ahead_lba);
    s32 track = has_disc ? core->GetCDROMMedia()->FindTrackFromLBA(state->head_lba, true) : -1;
    float character = ImGui::CalcTextSize("0").x;

    if (!ImGui::BeginTable("##cdrom_head", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("LBA", ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn("MSF", ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableHeadersRow();

    ImGui::TableNextRow();
    gui_debug_grid_label("HEAD");
    gui_debug_draw_cd_position(state->head_lba, k_cdrom_lead_in, has_disc);

    ImGui::TableNextRow();
    gui_debug_grid_label("AHEAD FROM");
    gui_debug_draw_cd_position(state->ahead_lba, k_cdrom_lead_in, ahead);

    ImGui::TableNextRow();
    gui_debug_grid_label("AHEAD TO");
    gui_debug_draw_cd_position(state->ahead_end, k_cdrom_lead_in, ahead);

    ImGui::TableNextRow();
    gui_debug_grid_label("TRACK");

    if (track >= 0)
        ImGui::TextColored(orange, "%02d", track + 1);
    else
        ImGui::TextColored(gray, "--");

    ImGui::EndTable();
}

static void draw_drive_audio_page(IdeCdRom* drive)
{
    IdeCdRom::IdeCdRom_State* state = drive->GetState();
    float character = ImGui::CalcTextSize("0").x;

    if (!ImGui::BeginTable("##cdrom_page", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 7);
    ImGui::TableSetupColumn("CHANNEL", ImGuiTableColumnFlags_WidthFixed, character * 7);
    ImGui::TableSetupColumn("VOLUME", ImGuiTableColumnFlags_WidthFixed, character * 7);
    ImGui::TableHeadersRow();

    ImGui::TableNextRow();
    gui_debug_grid_label("SOTC");
    ImGui::TextColored(state->sotc ? orange : gray, "%s", state->sotc ? "ON" : "OFF");

    for (int i = 0; i < 2; i++)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(violet, "PORT %d", i);
        ImGui::TableNextColumn();
        ImGui::TextColored(white, "$%02X", state->port_channel[i]);
        ImGui::TableNextColumn();
        ImGui::TextColored(white, "$%02X", state->port_volume[i]);
    }

    ImGui::EndTable();
}

static void draw_drive_packet(IdeCdRom* drive)
{
    IdeCdRom::IdeCdRom_State* state = drive->GetState();
    char bytes[IDE_CDROM_PACKET_SIZE * 3];
    hex_encode(state->packet, IDE_CDROM_PACKET_SIZE, bytes, sizeof(bytes), true, ' ');

    ImGui::BeginGroup();
    ImGui::TextColored(white, "$%02X %s", state->packet[0], GetCdRomPacketName(state->packet[0]));
    ImGui::TextColored(gray, "%s", bytes);
    ImGui::EndGroup();
}

static void draw_drive_sense(IdeCdRom* drive)
{
    IdeCdRom::IdeCdRom_State* state = drive->GetState();
    float character = ImGui::CalcTextSize("0").x;

    if (!ImGui::BeginTable("##cdrom_sense", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 18);

    gui_debug_grid_label("KEY");
    ImGui::TextColored(state->sense_key != 0 ? orange : gray, "$%X %s", state->sense_key,
        GetCdRomSenseKeyName(state->sense_key));

    gui_debug_grid_label("ASC/ASCQ");
    ImGui::TextColored(state->sense_asc != 0 ? white : gray, "$%02X/$%02X", state->sense_asc, state->sense_ascq);

    ImGui::EndTable();
}

static void draw_drive_audio(GeardoxCore* core, IdeCdRom* drive)
{
    static const int widths[4] = { 8, 16, 8, 16 };
    CdRomAudio::CdRomAudio_State* state = core->GetCDROMAudio()->GetState();
    bool active = state->play_state != CdRomAudio::CDROM_AUDIO_IDLE;
    u8 status = drive->PeekAudioStatus();
    GDOX_CdRomMSF msf;
    LbaToMsf(state->current_lba + k_cdrom_lead_in, &msf);

    ImGui::NewLine();
    ImGui::TextColored(cyan, "AUDIO");
    ImGui::Separator();

    if (!ImGui::BeginTable("##cdrom_audio", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(widths, 4);

    ImGui::TableNextRow();
    gui_debug_grid_label("STATUS");
    ImGui::TextColored(white, "$%02X %s", status, GetCdRomAudioStatusName(status));
    gui_debug_grid_label("PLAY");
    ImGui::TextColored(active ? blue : gray, "%s", k_debug_cdda_play_states[state->play_state % 3]);

    ImGui::TableNextRow();
    gui_debug_grid_label("RANGE");

    if (active)
        ImGui::TextColored(white, "%u - %u", state->start_lba, state->end_lba);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("POSITION");

    if (active)
    {
        ImGui::TextColored(white, "%u ", state->current_lba); ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextColored(orange, "%02u:%02u:%02u", msf.minutes, msf.seconds, msf.frames);
    }
    else
        ImGui::TextColored(gray, "--");

    ImGui::EndTable();
}

u32 gui_debug_cdrom_head(void)
{
    GeardoxCore* core = emu_get_core();
    CdRomAudio* audio = core->GetCDROMAudio();

    if (audio->IsPlaying() || audio->IsPaused())
        return audio->GetCurrentLBA();

    IdeCdRom* drive = core->GetCDROM();

    if (IsValidPointer(drive) && drive->IsAttached())
        return drive->GetHeadLBA();

    return core->GetCDROMMedia()->GetCurrentSector();
}

static void draw_drive_flag(const char* label, bool value, const char* on, const char* off, const ImVec4& color)
{
    gui_debug_grid_label(label);
    ImGui::TextColored(value ? color : gray, "%s", value ? on : off);
}

