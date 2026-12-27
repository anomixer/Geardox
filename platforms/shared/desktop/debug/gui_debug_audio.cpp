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

#define GUI_DEBUG_AUDIO_IMPORT
#include "gui_debug_audio.h"

#include <math.h>
#include "imgui.h"
#include "implot.h"
#include "fonts/IconsMaterialDesign.h"
#include "geardox.h"
#include "audio/audio.h"
#include "cdrom/cdrom_audio.h"
#include "drive/ide_cdrom.h"
#include "cdrom/cdrom_media.h"
#include "../config.h"
#include "../emu.h"
#include "../gui.h"
#include "../gui_colors.h"
#include "gui_debug_constants.h"
#include "gui_debug_widgets.h"

static const float k_scope_samples_per_pixel = 2.5f;
struct OPLAlgorithmLayout
{
    s8 x[4];
    s8 y[4];
    u8 links[3][2];
    int link_count;
    int operators;
    u8 carriers;
};

static const OPLAlgorithmLayout k_opl_algorithm_layouts[6] =
{
    { { 0, 1, 0, 0 }, { 0, 0, 0, 0 }, { { 0, 1 }, { 0, 0 }, { 0, 0 } }, 1, 2, 0x02 },
    { { 0, 1, 0, 0 }, { 0, 0, 0, 0 }, { { 0, 0 }, { 0, 0 }, { 0, 0 } }, 0, 2, 0x03 },
    { { 0, 1, 2, 3 }, { 0, 0, 0, 0 }, { { 0, 1 }, { 1, 2 }, { 2, 3 } }, 3, 4, 0x08 },
    { { 0, 1, 0, 1 }, { 0, 0, 1, 1 }, { { 0, 1 }, { 2, 3 }, { 0, 0 } }, 2, 4, 0x0A },
    { { 2, 0, 1, 2 }, { 1, 0, 0, 0 }, { { 1, 2 }, { 2, 3 }, { 0, 0 } }, 2, 4, 0x09 },
    { { 0, 0, 1, 1 }, { 1, 0, 0, 1 }, { { 1, 2 }, { 0, 0 }, { 0, 0 } }, 1, 4, 0x0D }
};

static const char* const k_opl_connection_names[6] = { "FM", "AM", "FM-FM", "FM-AM", "AM-FM", "AM-AM" };
static const char* const k_opl_operator_names[4][4] =
{
    { "OP1", "OP2", "OP3", "OP4" },
    { "BD1", "BD2", "", "" },
    { "HH", "SD", "", "" },
    { "TT", "CY", "", "" }
};
static const char* const k_opl_drum_names[4] = { "", "DRUM BD", "DRUM HH SD", "DRUM TT CY" };
static const char* const k_opl_rhythm_names[5] = { "BD", "SD", "TT", "CY", "HH" };
static const char* const k_dsp_format_names[6] = { "PCM 8", "PCM 16", "ADPCM 2", "ADPCM 3", "ADPCM 4", "SILENCE" };

struct MixerColumn
{
    const char* name;
    u8 left;
    u8 right;
    u8 left_shift;
    u8 right_shift;
    u8 mask;
};

static const int k_mixer_columns = 11;

static const MixerColumn k_ct1345_columns[k_mixer_columns] =
{
    { "MASTER", 0x22, 0x22, 5, 1, 7 },
    { "VOICE", 0x04, 0x04, 5, 1, 7 },
    { "FM", 0x26, 0x26, 5, 1, 7 },
    { "CD", 0x28, 0x28, 5, 1, 7 },
    { "LINE", 0x2E, 0x2E, 5, 1, 7 },
    { "MIC", 0x0A, 0xFF, 1, 0, 3 },
    { "SPKR", 0xFF, 0xFF, 0, 0, 0 },
    { "INPUT", 0xFF, 0xFF, 0, 0, 0 },
    { "OUTPUT", 0xFF, 0xFF, 0, 0, 0 },
    { "TREBLE", 0xFF, 0xFF, 0, 0, 0 },
    { "BASS", 0xFF, 0xFF, 0, 0, 0 }
};

static const MixerColumn k_ct1745_columns[k_mixer_columns] =
{
    { "MASTER", 0x30, 0x31, 3, 3, 31 },
    { "VOICE", 0x32, 0x33, 3, 3, 31 },
    { "FM", 0x34, 0x35, 3, 3, 31 },
    { "CD", 0x36, 0x37, 3, 3, 31 },
    { "LINE", 0x38, 0x39, 3, 3, 31 },
    { "MIC", 0x3A, 0xFF, 3, 0, 31 },
    { "SPKR", 0x3B, 0xFF, 6, 0, 3 },
    { "INPUT", 0x3F, 0x40, 6, 6, 3 },
    { "OUTPUT", 0x41, 0x42, 6, 6, 3 },
    { "TREBLE", 0x44, 0x45, 4, 4, 15 },
    { "BASS", 0x46, 0x47, 4, 4, 15 }
};
static const int k_gus_history = 128;
static const float k_gus_db_per_step = 0.0235f;

static float* scope_buffer = NULL;
static int opl_channel = 0;
static float gus_history[ULTRASOUND_VOICES][k_gus_history];
static int gus_history_position = 0;

static void draw_scope(const char* id, const s16* data, int stride, int count, float scale, ImVec2 size, const ImVec4& color);
static void draw_stereo_scope(const char* id, int source, float scale, ImVec2 size);
static bool draw_mute_button(const char* id, bool muted, const char* tooltip);
static bool draw_solo_button(const char* id, bool solo);
static int get_opl_channel_count(Audio* audio);
static int get_opl_chip(Audio* audio, int index);
static void get_opl_channel_name(Audio* audio, int index, char* name, size_t size);
static int get_opl_solo(Audio* audio);
static void set_opl_solo(Audio* audio, int index);
static void draw_opl_meters(Audio* audio, int count);
static void draw_opl_global(Audio* audio, int chip);
static void setup_opl_columns(void);
static void draw_opl_channel_select(Audio* audio, int count);
static void draw_opl_channel(Audio* audio, int count, int chip, int channel);
static void draw_switch(bool on);
static void draw_opl_algorithm(int algorithm);
static void draw_opl_frequency(u16 f_number, u8 block, bool active);
static void setup_audio_columns(void);
static bool begin_audio_panel(const char* id, int columns);
static void end_audio_panel(void);
static void draw_audio_flag(const char* label, bool on, const ImVec4& color);
static void draw_dsp_transfer(SoundBlaster* blaster);
static void draw_dsp(SoundBlaster* blaster);
static void draw_mixer(SoundBlaster* blaster);
static void draw_mixer_register(bool present, u8 value);
static void draw_midi_synth(const MidiSynth::MidiSynth_Status* status);
static void draw_midi_data(const MidiSynth::MidiSynth_Status* status);
static void draw_mpu(Audio* audio);
static void draw_mpu_tracks(MPU401::MPU401_State* state);
static void draw_awe32_summary(EMU8000* wavetable);
static void draw_awe32_voices(EMU8000* wavetable);
static void draw_gus_summary(UltraSound* gus);
static void draw_gus_global(UltraSound* gus, bool present);
static void draw_gus_channel(const char* label, int channel);
static void draw_gus_voices(UltraSound* gus);
static void draw_gus_flag(const char* label, bool on);
static void draw_gus_irq_flag(bool enabled, bool pending);
static s32 get_cdda_track(GeardoxCore* core);
static void draw_cdda_status(GeardoxCore* core);
static void draw_cdda_playback(GeardoxCore* core, IdeCdRom* drive);
static void draw_cdda_position(GeardoxCore* core, IdeCdRom* drive);
static void draw_cdda_gain(bool present, s32 gain);

void gui_debug_audio_init(void)
{
    scope_buffer = new float[GDOX_AUDIO_BUFFER_SIZE / 2];
}

void gui_debug_audio_destroy(void)
{
    SafeDeleteArray(scope_buffer);
}

void gui_debug_window_opl(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(202, 174), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(588, 423), ImGuiCond_FirstUseEver);
    ImGui::Begin("OPL", &config_debug.show_opl);

    Audio* audio = emu_get_core()->GetAudio();
    int count = get_opl_channel_count(audio);
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_FM);

    if (draw_mute_button("##fm_mute", muted, "Mute FM"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_FM, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##fm_mix", Audio::AUDIO_SOURCE_FM, 1.0f / 32768.0f, ImVec2(100, 50));

    ImGui::BeginDisabled(audio->GetOPLChips() == 0);
    ImGui::SameLine(0.0f, 16.0f);
    draw_opl_meters(audio, count);

    opl_channel = CLAMP(opl_channel, 0, count - 1);
    int chip = get_opl_chip(audio, opl_channel);
    int channel = opl_channel - (chip * OPL2_CHANNEL_COUNT);

    ImGui::PushFont(gui_default_font);
    draw_opl_global(audio, chip);
    draw_opl_channel(audio, count, chip, channel);
    ImGui::PopFont();
    ImGui::EndDisabled();

    ImGui::End();
    ImGui::PopStyleVar();
}

static int get_opl_channel_count(Audio* audio)
{
    int chips = MAX(audio->GetOPLChips(), 1);

    return audio->GetOPL(0)->GetModel() == OPL::OPL_MODEL_OPL3 ? OPL_CHANNEL_COUNT : chips * OPL2_CHANNEL_COUNT;
}

static int get_opl_chip(Audio* audio, int index)
{
    return audio->GetOPLChips() > 1 ? index / OPL2_CHANNEL_COUNT : 0;
}

static void get_opl_channel_name(Audio* audio, int index, char* name, size_t size)
{
    if (audio->GetOPLChips() > 1)
        snprintf(name, size, "CH %d %s", (index % OPL2_CHANNEL_COUNT) + 1, index < OPL2_CHANNEL_COUNT ? "LEFT" : "RIGHT");
    else
        snprintf(name, size, "CH %d", index + 1);
}

static int get_opl_solo(Audio* audio)
{
    int count = get_opl_channel_count(audio);
    int solo = -1;

    for (int i = 0; i < count; i++)
    {
        int chip = get_opl_chip(audio, i);

        if (audio->GetOPL(chip)->IsChannelMuted(i - (chip * OPL2_CHANNEL_COUNT)))
            continue;

        if (solo >= 0)
            return -1;

        solo = i;
    }

    return solo;
}

static void set_opl_solo(Audio* audio, int index)
{
    int count = get_opl_channel_count(audio);
    int solo = get_opl_solo(audio) == index ? -1 : index;

    for (int i = 0; i < count; i++)
    {
        int chip = get_opl_chip(audio, i);
        audio->GetOPL(chip)->SetChannelMute(i - (chip * OPL2_CHANNEL_COUNT), solo >= 0 && i != solo);
    }
}

static void draw_opl_meters(Audio* audio, int count)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    bool dual = audio->GetOPLChips() > 1;
    int samples = audio->GetFrameSamples() / 2;
    float gap = 3.0f;
    float split = dual ? 8.0f : 0.0f;
    float available = ImGui::GetContentRegionAvail().x - split - (gap * (count - 1));
    float width = CLAMP(floorf(available / count), 6.0f, 14.0f);
    char id[24];
    char name[16];

    for (int i = 0; i < count; i++)
    {
        int chip = get_opl_chip(audio, i);
        OPL* opl = audio->GetOPL(chip);
        int channel = i - (chip * OPL2_CHANNEL_COUNT);
        const s16* buffer = audio->GetFMChannelBuffer(i);
        int peak = 0;

        for (int s = 0; (s < samples) && (audio->GetOPLChips() != 0); s++)
            peak = MAX(peak, abs(buffer[s]));

        float level = MIN((float)peak / 4096.0f, 1.0f);

        if (i > 0)
            ImGui::SameLine(0.0f, dual && (i == OPL2_CHANNEL_COUNT) ? gap + split : gap);

        snprintf(id, sizeof(id), "##opl_meter%d", i);

        if (ImGui::InvisibleButton(id, ImVec2(width, 50.0f)))
            opl_channel = i;

        ImVec2 min = ImGui::GetItemRectMin();
        ImVec2 max = ImGui::GetItemRectMax();

        draw_list->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg));
        draw_list->AddRectFilled(ImVec2(min.x, max.y - ((max.y - min.y) * level)), max,
            ImGui::GetColorU32(opl->IsChannelMuted(channel) ? mid_gray : green));

        if (i == opl_channel)
            draw_list->AddRect(min, max, ImGui::GetColorU32(accent));

        if (ImGui::IsItemHovered())
        {
            get_opl_channel_name(audio, i, name, sizeof(name));
            ImGui::PushFont(gui_roboto_font);
            ImGui::SetTooltip("%s", name);
            ImGui::PopFont();
        }
    }
}

static void draw_opl_global(Audio* audio, int chip)
{
    OPL* opl = audio->GetOPL(chip);
    OPL::OPL_State* state = opl->GetState();
    bool opl3 = opl->GetModel() == OPL::OPL_MODEL_OPL3;
    bool rhythm = (state->rhythm & k_opl_rhythm_enable) != 0;
    u8 status = opl->Peek(0);
    u8 four_op = opl->GetRegister(0x104) & 0x3F;
    float space = ImGui::CalcTextSize(" ").x;
    double periods[OPL_TIMERS];

    for (int i = 0; i < OPL_TIMERS; i++)
        periods[i] = (256 - state->timer_reload[i]) * (i == 0 ? 4.0 : 16.0) * 1000.0 / k_opl_native_sample_rate;

    if (audio->GetOPLChips() == 0)
        ImGui::TextColored(cyan, "NO FM CHIP");
    else if (audio->GetOPLChips() > 1)
        ImGui::TextColored(cyan, "YM3812 OPL2 %s", chip == 0 ? "LEFT" : "RIGHT");
    else
        ImGui::TextColored(cyan, "%s", opl3 ? "YMF262 OPL3" : "YM3812 OPL2");

    ImGui::Separator();

    if (!ImGui::BeginTable("##opl_global", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_opl_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("STATUS");
    ImGui::TextColored(white, "$%02X", status); ImGui::SameLine(0.0f, space);
    ImGui::TextColored((status & 0x80) != 0 ? yellow : gray, "IRQ");

    for (int i = 0; i < OPL_TIMERS; i++)
    {
        gui_debug_grid_label(i == 0 ? "TIMER 1" : "TIMER 2");
        ImGui::TextColored(white, "$%02X", state->timer_reload[i]); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(white, "%.3f ms", periods[i]);
    }

    ImGui::TableNextRow();
    gui_debug_grid_label("ADDRESS");
    ImGui::TextColored(white, "$%03X", state->address);

    for (int i = 0; i < OPL_TIMERS; i++)
    {
        gui_debug_grid_label("");
        ImGui::TextColored(state->timer_start[i] ? green : gray, "RUN"); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(state->timer_mask[i] ? yellow : gray, "MASK"); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(state->timer_flag[i] ? yellow : gray, "FLAG");
    }

    ImGui::TableNextRow();

    if (opl3)
    {
        gui_debug_grid_label("NEW");
        draw_switch(state->new_mode != 0);
    }
    else
    {
        gui_debug_grid_label("WAVE SEL");
        draw_switch(state->waveform_enable != 0);
    }

    gui_debug_grid_label("AM DEPTH");
    ImGui::TextColored(white, "%s", state->tremolo_shift == 2 ? "4.8 dB" : "1.0 dB");
    gui_debug_grid_label("VIB DEPTH");
    ImGui::TextColored(white, "%s", state->vibrato_shift == 0 ? "14 CENT" : "7 CENT");

    ImGui::TableNextRow();

    if (opl3)
    {
        gui_debug_grid_label("4-OP");
        ImGui::TextColored(four_op != 0 ? white : gray, "$%02X", four_op);
    }
    else
    {
        gui_debug_grid_label("CSM");
        draw_switch(state->csm_enable != 0);
    }

    gui_debug_grid_label("NOTE SEL");
    ImGui::TextColored(white, "%d", state->note_select);
    gui_debug_grid_label("RHYTHM");
    ImGui::TextColored(rhythm ? green : gray, "%-3s", rhythm ? "ON" : "OFF");

    for (int i = 0; i < 5; i++)
    {
        ImGui::SameLine(0.0f, space);
        ImGui::TextColored(rhythm && IS_SET_BIT(state->rhythm, 4 - i) ? green : gray, "%s", k_opl_rhythm_names[i]);
    }

    ImGui::EndTable();
}

static void setup_opl_columns(void)
{
    static const int widths[6] = { 8, 9, 8, 15, 9, 18 };
    gui_debug_fixed_columns(widths, 6);
}

static void draw_opl_channel_select(Audio* audio, int count)
{
    char name[16];
    float width = 0.0f;

    for (int i = 0; i < count; i++)
    {
        get_opl_channel_name(audio, i, name, sizeof(name));
        width = MAX(width, ImGui::CalcTextSize(name).x);
    }

    ImGui::BeginGroup();
    ImGui::TextColored(cyan, "CHANNEL");
    ImGui::SetNextItemWidth(width + (ImGui::GetStyle().FramePadding.x * 2.0f) + ImGui::GetFrameHeight());
    get_opl_channel_name(audio, opl_channel, name, sizeof(name));

    if (ImGui::BeginCombo("##opl_channel_select", name))
    {
        for (int i = 0; i < count; i++)
        {
            bool selected = i == opl_channel;
            get_opl_channel_name(audio, i, name, sizeof(name));

            if (ImGui::Selectable(name, selected))
                opl_channel = i;

            if (selected)
                ImGui::SetItemDefaultFocus();
        }

        ImGui::EndCombo();
    }

    ImGui::EndGroup();
}

static void draw_opl_channel(Audio* audio, int count, int chip, int channel)
{
    OPL* opl = audio->GetOPL(chip);
    OPL::OPL_State* state = opl->GetState();
    bool opl3 = opl->GetModel() == OPL::OPL_MODEL_OPL3;
    u8 type = state->channels[channel].type;
    int pair = state->channels[channel].pair;
    bool four_op = opl3 && (((type == OPL::OPL_CHANNEL_4OP) && ((state->channels[pair].algorithm & 0x04) != 0)) ||
        ((type == OPL::OPL_CHANNEL_4OP_PAIR) && ((state->channels[channel].algorithm & 0x04) != 0)));
    int first = (four_op && (type == OPL::OPL_CHANNEL_4OP_PAIR)) ? pair : channel;
    int last = (four_op && (type == OPL::OPL_CHANNEL_4OP)) ? pair : channel;
    OPL::OPL_Channel& ch = state->channels[first];
    OPL::OPL_Channel& output = state->channels[last];
    int drum = (type == OPL::OPL_CHANNEL_DRUM) && (channel >= 6) && (channel <= 8) ? channel - 5 : 0;
    int operator_count = four_op ? 4 : 2;
    int index = (chip * OPL2_CHANNEL_COUNT) + last;
    int algorithm = four_op ? 2 + (output.algorithm & 0x03) : ch.connection & 0x01;
    u8 operators[4] = { ch.operators[0], ch.operators[1], output.operators[0], output.operators[1] };
    bool muted = opl->IsChannelMuted(last);
    bool keys[4];
    bool key = false;
    char id[32];

    for (int i = 0; i < operator_count; i++)
    {
        keys[i] = (state->operators[operators[i]].key | state->csm_key) != 0;
        key = key || keys[i];
    }

    ImGui::NewLine();
    draw_opl_channel_select(audio, count);

    ImGui::SameLine(0.0f, 16.0f);
    ImGui::BeginGroup();
    snprintf(id, sizeof(id), "##opl_mute%d", index);

    if (draw_mute_button(id, muted, "Mute Channel"))
        opl->SetChannelMute(last, !muted);

    snprintf(id, sizeof(id), "##opl_solo%d", index);

    if (draw_solo_button(id, get_opl_solo(audio) == index))
        set_opl_solo(audio, index);

    ImGui::EndGroup();

    ImGui::SameLine();
    snprintf(id, sizeof(id), "##opl_scope%d", index);
    draw_scope(id, audio->GetFMChannelBuffer(index), 1, audio->GetFrameSamples() / 2, 1.0f / 4096.0f,
        ImVec2(100, 50), white);

    if (drum == 0)
    {
        ImGui::SameLine(0.0f, 20.0f);
        draw_opl_algorithm(algorithm);
    }

    ImGui::Separator();

    float space = ImGui::CalcTextSize(" ").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    if (ImGui::BeginTable("##opl_channel", 6, flags))
    {
        setup_opl_columns();

        ImGui::TableNextRow();
        gui_debug_grid_label("F-NUMBER");
        ImGui::TextColored(white, "$%03X", ch.f_number);
        gui_debug_grid_label("TYPE");

        if (drum != 0)
            ImGui::TextColored(orange, "%s", k_opl_drum_names[drum]);
        else if (four_op)
            ImGui::TextColored(blue, "4-OP %d+%d", first + 1, last + 1);
        else
            ImGui::TextColored(blue, "2-OP");

        gui_debug_grid_label("KEY ON");

        for (int i = 0; i < operator_count; i++)
        {
            if (i > 0)
                ImGui::SameLine(0.0f, space);

            ImGui::TextColored(keys[i] ? green : gray, "%s", k_opl_operator_names[drum][i]);
        }

        ImGui::TableNextRow();
        gui_debug_grid_label("BLOCK");
        ImGui::TextColored(white, "%d", ch.block);
        gui_debug_grid_label("CONNECT");
        ImGui::TextColored(drum < 2 ? white : gray, "%s", k_opl_connection_names[algorithm]);
        gui_debug_grid_label("NOTE");
        draw_opl_frequency(ch.f_number, ch.block, key);

        ImGui::TableNextRow();
        gui_debug_grid_label("FEEDBACK");
        ImGui::TextColored(drum < 2 ? white : gray, "%d", ch.feedback);
        gui_debug_grid_label("PAN");

        if (opl3)
        {
            ImGui::TextColored(output.pan_left ? green : gray, "L"); ImGui::SameLine(0.0f, space);
            ImGui::TextColored(output.pan_right ? green : gray, "R");
        }
        else
            ImGui::TextColored(gray, "--");

        gui_debug_grid_label("OUTPUT");
        ImGui::TextColored(white, "%d", opl->GetChannelOutput(last));

        ImGui::EndTable();
    }

    ImGui::NewLine();

    if (ImGui::BeginTable("##opl_operators", 16, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV))
    {
        static const char* headers[16] =
        {
            "OP", "AR", "DR", "SL", "RR", "TL", "KSL", "MUL", "WAVE", "AM", "VIB", "EGT", "KSR", "PHASE", "ENV", "LEVEL"
        };

        for (int i = 0; i < 15; i++)
            ImGui::TableSetupColumn(headers[i]);

        ImGui::TableSetupColumn(headers[15], ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableHeadersRow();

        for (int i = 0; i < 4; i++)
        {
            if (i >= operator_count)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(gray, "%s", k_opl_operator_names[0][i]);
                continue;
            }

            OPL::OPL_Operator& op = state->operators[operators[i]];
            u32 attenuation = MIN((u32)op.envelope_output, (u32)k_opl_envelope_silent);
            float level = 1.0f - (float)attenuation / (float)k_opl_envelope_silent;
            bool silent = attenuation >= (u32)k_opl_envelope_silent;
            int envelope = op.envelope_state & 3;
            ImVec4 envelope_color = silent ? gray : envelope == 0 ? green : envelope == 1 ? orange :
                envelope == 2 ? yellow : red;

            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextColored(cyan, "%s", k_opl_operator_names[drum][i]);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.attack_rate);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.decay_rate);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.sustain_level & 0x0F);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.release_rate);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.total_level);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.key_scale_level);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.multiple);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "%d", op.waveform);
            ImGui::TableNextColumn(); draw_switch(op.tremolo != 0);
            ImGui::TableNextColumn(); draw_switch(op.vibrato != 0);
            ImGui::TableNextColumn(); draw_switch(op.sustain != 0);
            ImGui::TableNextColumn(); draw_switch(op.key_scale_rate != 0);
            ImGui::TableNextColumn(); ImGui::TextColored(white, "$%03X", op.phase_output & 0x3FF);
            ImGui::TableNextColumn(); ImGui::TextColored(envelope_color, "%s", k_debug_opl_envelope_names[envelope]);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, keys[i] ? green : gray);
            ImGui::ProgressBar(level, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), "");
            ImGui::PopStyleColor();

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("ENVELOPE $%03X", op.envelope);
        }

        ImGui::EndTable();
    }
}

static void draw_switch(bool on)
{
    ImGui::TextColored(on ? green : gray, "%s", on ? "ON" : "OFF");
}

static void draw_opl_algorithm(int algorithm)
{
    const OPLAlgorithmLayout& layout = k_opl_algorithm_layouts[algorithm];
    float box = ImGui::GetTextLineHeight() + 2.0f;
    float cell = box + 5.0f;
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImVec2 centers[4];

    for (int i = 0; i < layout.operators; i++)
        centers[i] = ImVec2(origin.x + layout.x[i] * cell + box * 0.5f, origin.y + layout.y[i] * cell + box * 0.5f);

    for (int i = 0; i < layout.link_count; i++)
        draw_list->AddLine(centers[layout.links[i][0]], centers[layout.links[i][1]], ImColor(mid_gray), 1.0f);

    for (int i = 0; i < layout.operators; i++)
    {
        bool carrier = IS_SET_BIT(layout.carriers, i);
        ImVec2 box_min(centers[i].x - box * 0.5f, centers[i].y - box * 0.5f);
        ImVec2 box_max(centers[i].x + box * 0.5f, centers[i].y + box * 0.5f);
        char text[2] = { (char)('1' + i), 0 };
        ImVec2 text_size = ImGui::CalcTextSize(text);

        draw_list->AddRectFilled(box_min, box_max, ImColor(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg)));
        draw_list->AddRect(box_min, box_max, ImColor(carrier ? green : orange));
        draw_list->AddText(ImVec2(centers[i].x - text_size.x * 0.5f, centers[i].y - text_size.y * 0.5f), ImColor(white),
            text);
    }

    ImGui::Dummy(ImVec2(3 * cell + box, cell + box));

    if (ImGui::IsItemHovered())
    {
        ImGui::PushFont(gui_roboto_font);
        ImGui::SetTooltip("%s connection\nCarriers in green, modulators in orange", k_opl_connection_names[algorithm]);
        ImGui::PopFont();
    }
}

static void draw_opl_frequency(u16 f_number, u8 block, bool active)
{
    double hz = (double)f_number * (double)k_opl_native_sample_rate * (double)(1 << block) / (double)(1 << 20);
    char name[16] = "--";

    if (f_number == 0)
    {
        ImGui::TextColored(gray, "--");
        return;
    }

    if (hz >= 8.0)
    {
        int midi = (int)floor(69.0 + 12.0 * log2(hz / 440.0) + 0.5);
        snprintf(name, sizeof(name), "%s%d", k_debug_note_names[midi % 12], midi / 12 - 1);
    }

    ImGui::TextColored(active ? orange : gray, "%-4s", name); ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
    ImGui::TextColored(active ? white : gray, "%.2f Hz", hz);
}

void gui_debug_window_sound_blaster(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(220, 200), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(549, 333), ImGuiCond_FirstUseEver);
    ImGui::Begin("Sound Blaster", &config_debug.show_sound_blaster);

    Audio* audio = emu_get_core()->GetAudio();
    SoundBlaster* blaster = audio->GetSoundBlaster();
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_PCM);

    if (draw_mute_button("##pcm_mute", muted, "Mute PCM"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_PCM, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##pcm_mix", Audio::AUDIO_SOURCE_PCM, 1.0f / 32768.0f, ImVec2(100, 50));

    ImGui::PushFont(gui_default_font);
    ImGui::BeginDisabled(!blaster->HasDSP());
    ImGui::SameLine(0.0f, 16.0f);
    draw_dsp_transfer(blaster);
    draw_dsp(blaster);
    ImGui::EndDisabled();
    draw_mixer(blaster);
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void setup_audio_columns(void)
{
    static const int widths[6] = { 9, 12, 9, 12, 9, 12 };
    gui_debug_fixed_columns(widths, 6);
}

static bool begin_audio_panel(const char* id, int columns)
{
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 0.0f));

    if (ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingFixedFit))
        return true;

    ImGui::PopStyleVar();
    return false;
}

static void end_audio_panel(void)
{
    ImGui::EndTable();
    ImGui::PopStyleVar();
}

static void draw_audio_flag(const char* label, bool on, const ImVec4& color)
{
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
    ImGui::TextColored(on ? color : gray, "%s", label);
}

static void draw_dsp_transfer(SoundBlaster* blaster)
{
    SoundBlaster::SoundBlaster_Transfer& transfer = blaster->GetState()->transfer;
    float character = ImGui::CalcTextSize("0").x;
    bool active = transfer.active;
    u32 done = transfer.length - MIN(transfer.remaining, transfer.length);
    float progress = transfer.length != 0 ? (float)done / (float)transfer.length : 0.0f;
    char overlay[32];

    if (!begin_audio_panel("##dsp_transfer", 2))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow();
    gui_debug_grid_label("TRANSFER");
    ImGui::TextColored(!active ? gray : transfer.paused ? yellow : green, "%-7s",
        !active ? "IDLE" : transfer.paused ? "PAUSED" : "RUNNING");
    draw_audio_flag("AUTO", transfer.auto_init, green);
    draw_audio_flag("HIGH", transfer.high_speed, green);
    draw_audio_flag("INPUT", transfer.input, green);
    draw_audio_flag("EXIT", transfer.exit_pending, yellow);

    ImGui::TableNextRow();
    gui_debug_grid_label("FORMAT");
    ImGui::TextColored(active ? blue : gray, "%s", k_dsp_format_names[MIN(transfer.format, (u8)5)]);
    draw_audio_flag(blaster->IsStereo() ? "STEREO" : "MONO", active, white);
    draw_audio_flag(transfer.is_signed ? "SIGNED" : "UNSIGNED", active, white);
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
    ImGui::TextColored(active ? white : gray, "%u Hz", blaster->GetSampleRate());

    ImGui::TableNextRow();
    gui_debug_grid_label("BLOCK");
    snprintf(overlay, sizeof(overlay), "%u/%u", done, transfer.length);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, active ? green : gray);
    ImGui::ProgressBar(progress, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), overlay);
    ImGui::PopStyleColor();

    end_audio_panel();
}

static void draw_dsp(SoundBlaster* blaster)
{
    SoundBlaster::SoundBlaster_State* state = blaster->GetState();
    SoundBlaster::SoundBlaster_Transfer& transfer = state->transfer;
    float space = ImGui::CalcTextSize(" ").x;
    u8 output = state->output_count != 0 ? state->output[state->output_head] : state->last_output;

    if (blaster->HasDSP())
        ImGui::TextColored(cyan, "DSP %d.%02d", blaster->GetVersionMajor(), blaster->GetVersionMinor());
    else
        ImGui::TextColored(cyan, "NO DSP");

    ImGui::Separator();

    if (!ImGui::BeginTable("##dsp", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_audio_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("IRQ");
    ImGui::TextColored(white, "%d", state->irq_line);
    draw_audio_flag("8", state->irq_8, yellow);
    draw_audio_flag("16", state->irq_16, yellow);
    draw_audio_flag("MPU", state->irq_mpu, yellow);
    gui_debug_grid_label("DMA");
    ImGui::TextColored(white, "%d", state->dma_8); ImGui::SameLine(0.0f, space);

    if (state->dma_16 >= 0)
        ImGui::TextColored(white, "%d", state->dma_16);
    else
        ImGui::TextColored(gray, "-");

    draw_audio_flag("DRQ", state->requesting, yellow);
    gui_debug_grid_label("SPEAKER");
    draw_switch(state->speaker);

    ImGui::TableNextRow();
    gui_debug_grid_label("COMMAND");
    ImGui::TextColored(white, "$%02X", state->command);
    gui_debug_grid_label("OPERANDS");
    ImGui::TextColored(state->operands_needed != 0 ? yellow : gray, "%d/%d", state->operand_count,
        state->operands_needed);
    gui_debug_grid_label("OUTPUT");
    ImGui::TextColored(state->output_count != 0 ? yellow : gray, "%d", state->output_count);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "$%02X", output);

    ImGui::TableNextRow();
    gui_debug_grid_label("SET BLOCK");
    ImGui::TextColored(white, "%u", state->block_size);
    gui_debug_grid_label("NEXT");
    ImGui::TextColored(transfer.next_pending ? white : gray, "%u", transfer.next_length);
    gui_debug_grid_label("MIDI");
    ImGui::TextColored(state->midi_uart ? green : gray, "%s", state->midi_uart ? "UART" : "OFF");

    ImGui::EndTable();
}

static void draw_mixer(SoundBlaster* blaster)
{
    SoundBlaster::SoundBlaster_State* state = blaster->GetState();
    const u8* mixer = state->mixer;
    bool present = blaster->HasMixer();
    bool pro = present && (blaster->GetVersionMajor() < 4);
    bool sb16 = present && !pro;
    const MixerColumn* columns = pro ? k_ct1345_columns : k_ct1745_columns;
    float cutoff = blaster->GetFilterCutoff();
    ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV;
    static const char* const k_sources[4] = { "MIC", "CD", "MIC", "LINE" };
    static const char* const k_outputs[3] = { "OUT VOICE", "OUT FM", "OUT CD" };

    ImGui::NewLine();
    ImGui::TextColored(cyan, "%s", pro ? "MIXER CT1345" : sb16 ? "MIXER CT1745" : "NO MIXER");
    ImGui::Separator();
    ImGui::BeginDisabled(!present);

    if (ImGui::BeginTable("##mixer_levels", k_mixer_columns + 1, flags))
    {
        ImGui::TableSetupColumn("");

        for (int i = 0; i < k_mixer_columns; i++)
            ImGui::TableSetupColumn(k_ct1745_columns[i].name);

        ImGui::TableHeadersRow();

        for (int side = 0; side < 2; side++)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(violet, "%s", side == 0 ? "LEFT" : "RIGHT");

            for (int i = 0; i < k_mixer_columns; i++)
            {
                const MixerColumn& column = columns[i];
                u8 reg = side == 0 ? column.left : column.right;
                ImGui::TableNextColumn();

                if (!present || (reg == 0xFF))
                {
                    ImGui::TextColored(gray, "--");
                    continue;
                }

                int level = (mixer[reg] >> (side == 0 ? column.left_shift : column.right_shift)) & column.mask;
                ImGui::TextColored(level != 0 ? white : gray, "%d", level);
            }
        }

        ImGui::EndTable();
    }

    if (ImGui::BeginTable("##mixer", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
    {
        setup_audio_columns();

        ImGui::TableNextRow();
        gui_debug_grid_label("INDEX");
        ImGui::TextColored(white, "$%02X", state->mixer_index);
        gui_debug_grid_label("FILTER");

        if (cutoff > 0.0f)
            ImGui::TextColored(white, "%.0f Hz", cutoff);
        else
            ImGui::TextColored(gray, "OFF");

        gui_debug_grid_label("STEREO");

        if (pro)
            draw_switch((mixer[0x0E] & k_sound_blaster_stereo_switch) != 0);
        else
            ImGui::TextColored(gray, "--");

        ImGui::TableNextRow();

        for (int i = 0; i < 3; i++)
        {
            int source = i == 0 ? SoundBlaster::SOUND_BLASTER_SOURCE_VOICE : i == 1 ?
                SoundBlaster::SOUND_BLASTER_SOURCE_FM : SoundBlaster::SOUND_BLASTER_SOURCE_CD;

            gui_debug_grid_label(k_outputs[i]);
            ImGui::TextColored(white, "%.2f %.2f", blaster->GetGain(source, false) / 32768.0,
                blaster->GetGain(source, true) / 32768.0);
        }

        ImGui::TableNextRow();
        gui_debug_grid_label("INPUT");

        if (pro)
            ImGui::TextColored(white, "%s", k_sources[(mixer[0x0C] >> 1) & 0x03]);
        else
            ImGui::TextColored(gray, "--");

        gui_debug_grid_label("IN FILTER");

        if (pro && ((mixer[0x0C] & 0x20) == 0))
            ImGui::TextColored(white, "%s", (mixer[0x0C] & 0x08) != 0 ? "8.8 kHz" : "3.2 kHz");
        else
            ImGui::TextColored(gray, "%s", pro ? "OFF" : "--");

        gui_debug_grid_label("MIC AGC");

        if (sb16)
            draw_switch((mixer[0x43] & 0x01) == 0);
        else
            ImGui::TextColored(gray, "--");

        ImGui::TableNextRow();
        gui_debug_grid_label("OUT SW");
        draw_mixer_register(sb16, mixer[0x3C]);
        gui_debug_grid_label("IN SW L");
        draw_mixer_register(sb16, mixer[0x3D]);
        gui_debug_grid_label("IN SW R");
        draw_mixer_register(sb16, mixer[0x3E]);

        ImGui::EndTable();
    }

    ImGui::EndDisabled();
}

static void draw_mixer_register(bool present, u8 value)
{
    if (present)
        ImGui::TextColored(white, "$%02X", value);
    else
        ImGui::TextColored(gray, "--");
}

void gui_debug_window_midi(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(240, 180), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(517, 334), ImGuiCond_FirstUseEver);
    ImGui::Begin("MIDI", &config_debug.show_midi);

    Audio* audio = emu_get_core()->GetAudio();
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_MIDI);
    MidiSynth::MidiSynth_Status status;
    audio->GetMidiSynth()->GetStatus(&status);

    if (draw_mute_button("##midi_mute", muted, "Mute MIDI"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_MIDI, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##midi_mix", Audio::AUDIO_SOURCE_MIDI, 1.0f / 32768.0f, ImVec2(100, 50));

    ImGui::PushFont(gui_default_font);
    ImGui::SameLine(0.0f, 16.0f);
    draw_midi_synth(&status);
    draw_midi_data(&status);
    draw_mpu(audio);

    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_midi_synth(const MidiSynth::MidiSynth_Status* status)
{
    static const char* const k_engines[GDOX_MIDI_ENGINE_COUNT] = { "PORT", "MT-32", "SOUNDFONT" };
    float character = ImGui::CalcTextSize("0").x;
    bool builtin = status->engine != GDOX_MIDI_ENGINE_NONE;

    if (!begin_audio_panel("##midi_synth", 4))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 7);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 7);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow();
    gui_debug_grid_label("ENGINE");
    ImGui::TextColored(builtin ? green : gray, "%s", k_engines[status->engine]);
    gui_debug_grid_label("VOICES");
    ImGui::TextColored(status->voices > 0 ? yellow : gray, "%d/%d", status->voices, status->max_voices);

    ImGui::TableNextRow();
    gui_debug_grid_label("RENDER");
    ImGui::TextColored(white, "%.2f ms", status->render_ms);
    gui_debug_grid_label("DROPPED");
    ImGui::TextColored(status->dropped > 0 ? red : gray, "%u", status->dropped);

    end_audio_panel();
}

static void draw_midi_data(const MidiSynth::MidiSynth_Status* status)
{
    static const int widths[3] = { 9, 17, 9 };

    if (!ImGui::BeginTable("##midi_data", 4, ImGuiTableFlags_SizingFixedFit))
        return;

    gui_debug_fixed_columns(widths, 3);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow();
    gui_debug_grid_label("MT-32");
    ImGui::TextColored(status->mt32_open ? white : gray, "%s", status->mt32_open ? status->mt32_name : "--");
    gui_debug_grid_label("SOUNDFONT");

    if (status->soundfont_open)
    {
        ImGui::TextColored(white, "%s", get_filename(status->soundfont_path));

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", status->soundfont_path);
    }
    else
        ImGui::TextColored(gray, "--");

    ImGui::EndTable();
}

static void draw_mpu(Audio* audio)
{
    MPU401* mpu = audio->GetMPU401();
    MPU401::MPU401_State* state = mpu->GetState();
    bool present = audio->HasMPU();
    bool capable = present && mpu->IsIntelligent();
    bool intelligent = capable && !state->uart;
    bool clock_to_host = (state->switches & k_mpu401_switch_clock_to_host) != 0;
    float space = ImGui::CalcTextSize(" ").x;
    int irq = audio->IsMPUStandalone() ? 9 : audio->GetSoundBlaster()->GetState()->irq_line;

    if (present)
        ImGui::TextColored(cyan, "MPU-401 AT %03Xh, IRQ %d", k_mpu401_port, irq);
    else
        ImGui::TextColored(cyan, "NO MPU-401");

    ImGui::Separator();
    ImGui::BeginDisabled(!present);

    if (ImGui::BeginTable("##mpu", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
    {
        setup_audio_columns();

        ImGui::TableNextRow();
        gui_debug_grid_label("MODE");
        ImGui::TextColored(blue, "%s", !capable ? "UART ONLY" : state->uart ? "UART" : "INTELLIGENT");
        gui_debug_grid_label("UART");
        draw_switch(state->uart);
        gui_debug_grid_label("FIFO");
        ImGui::TextColored(state->count != 0 ? yellow : gray, "%d", state->count);

        ImGui::BeginDisabled(present && !intelligent);

        ImGui::TableNextRow();
        gui_debug_grid_label("PLAY");
        draw_switch(state->playing);
        gui_debug_grid_label("RECORD");
        ImGui::TextColored(state->recording != MPU401::MPU401_RECORD_OFF ? green : gray, "%s",
            k_debug_mpu_records[state->recording < 3 ? state->recording : 0]);
        gui_debug_grid_label("RUNNING");
        draw_switch(state->running);

        ImGui::TableNextRow();
        gui_debug_grid_label("TEMPO");
        ImGui::TextColored(white, "%u BPM", mpu->GetEffectiveTempo());
        gui_debug_grid_label("RAW");
        ImGui::TextColored(white, "%d", state->tempo); ImGui::SameLine(0.0f, space);
        ImGui::TextColored(white, "$%02X", state->relative);
        gui_debug_grid_label("TIMEBASE");
        ImGui::TextColored(white, "%d", state->timebase);

        ImGui::TableNextRow();
        gui_debug_grid_label("CLK->HOST");
        draw_switch(clock_to_host);
        gui_debug_grid_label("RATE");
        ImGui::TextColored(white, "$%02X", state->cth_rate);

        ImGui::EndDisabled();
        ImGui::EndTable();
    }

    ImGui::BeginDisabled(present && !intelligent);
    draw_mpu_tracks(state);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
}

static void draw_mpu_tracks(MPU401::MPU401_State* state)
{
    static const char* const k_rows[4] = { "ACTIVE", "COUNT", "WAIT", "STATUS" };
    ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;

    ImGui::NewLine();
    ImGui::TextColored(cyan, "TRACKS");
    ImGui::Separator();

    if (!ImGui::BeginTable("##mpu_tracks", MPU401_TRACKS + 2, flags))
        return;

    ImGui::TableSetupColumn("");

    for (int i = 0; i < MPU401_TRACKS; i++)
    {
        char name[4];
        snprintf(name, sizeof(name), "%d", i + 1);
        ImGui::TableSetupColumn(name);
    }

    ImGui::TableSetupColumn("COND");
    ImGui::TableHeadersRow();

    for (int row = 0; row < 4; row++)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(violet, "%s", k_rows[row]);

        for (int i = 0; i < MPU401_TRACKS + 1; i++)
        {
            bool conductor = i == MPU401_TRACKS;
            MPU401::MPU401_Track& track = conductor ? state->conductor : state->tracks[i];
            bool active = conductor ? state->conductor_on : (state->active & (1 << i)) != 0;
            ImGui::TableNextColumn();

            switch (row)
            {
                case 0:
                    draw_switch(active);
                    break;
                case 1:
                    ImGui::TextColored(active ? white : gray, "$%02X", track.counter);
                    break;
                case 2:
                    ImGui::TextColored(track.waiting ? yellow : gray, "%s", track.waiting ? "YES" : "NO");
                    break;
                default:
                    if (conductor)
                        ImGui::TextColored(gray, "--");
                    else
                        ImGui::TextColored(track.status != 0 ? white : gray, "$%02X", track.status);
                    break;
            }
        }
    }

    ImGui::EndTable();
}

void gui_debug_window_awe32(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(260, 180), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(775, 466), ImGuiCond_FirstUseEver);
    ImGui::Begin("AWE32", &config_debug.show_awe32);

    Audio* audio = emu_get_core()->GetAudio();
    EMU8000* wavetable = audio->GetWavetable();
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_WAVETABLE);

    if (draw_mute_button("##awe32_mute", muted, "Mute AWE32"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_WAVETABLE, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##awe32_mix", Audio::AUDIO_SOURCE_WAVETABLE, 1.0f / 32768.0f, ImVec2(100, 50));

    ImGui::PushFont(gui_default_font);
    ImGui::BeginDisabled(!audio->HasWavetable());
    ImGui::SameLine(0.0f, 16.0f);
    draw_awe32_summary(wavetable);
    draw_awe32_voices(wavetable);
    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_awe32_summary(EMU8000* wavetable)
{
    static const char* const k_streams[EMU8000::EMU8000_STREAM_COUNT] = { "READ L", "READ R", "WRITE L", "WRITE R" };
    EMU8000::EMU8000_State* state = wavetable->GetState();
    float character = ImGui::CalcTextSize("0").x;

    if (!begin_audio_panel("##awe32_summary", 6))
        return;

    for (int i = 0; i < 3; i++)
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 10);
    }

    ImGui::TableNextRow();
    gui_debug_grid_label("ROM");
    ImGui::TextColored(wavetable->GetROMCRC() != 0 ? white : red, "%08X", wavetable->GetROMCRC());
    gui_debug_grid_label("POINTER");
    ImGui::TextColored(white, "R%d V%02d", state->pointer >> 5, state->pointer & 0x1F);
    gui_debug_grid_label("COUNTER");
    ImGui::TextColored(white, "$%04X", (u16)state->sample_counter);

    ImGui::TableNextRow();
    gui_debug_grid_label("HWCF1");
    ImGui::TextColored(white, "$%04X", state->config[29] & 0xFFFF);
    gui_debug_grid_label("HWCF2");
    ImGui::TextColored(white, "$%04X", state->config[30] & 0xFFFF);
    gui_debug_grid_label("HWCF3");
    ImGui::TextColored(white, "$%04X", state->config[31] & 0xFFFF);
    draw_audio_flag("OUT", (state->config[31] & 0x04) != 0, green);

    for (int i = 0; i < EMU8000::EMU8000_STREAM_COUNT; i++)
    {
        if ((i % 2) == 0)
            ImGui::TableNextRow();

        gui_debug_grid_label(k_streams[i]);
        ImGui::TextColored(white, "$%06X", state->streams[i].address);
    }

    end_audio_panel();
}

static void draw_awe32_voices(EMU8000* wavetable)
{
    static const char* const k_stages[EMU8000::EMU8000_STAGE_COUNT] = { "DELAY", "ATTACK", "HOLD", "DECAY" };
    EMU8000::EMU8000_State* state = wavetable->GetState();
    float character = ImGui::CalcTextSize("0").x;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;

    ImGui::NewLine();
    ImGui::TextColored(cyan, "VOICES");
    ImGui::Separator();

    if (!ImGui::BeginTable("##awe32_voices", 12, flags))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("V", ImGuiTableColumnFlags_WidthFixed, character * 3);
    ImGui::TableSetupColumn("ADDRESS", ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn("START", ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn("END", ImGuiTableColumnFlags_WidthFixed, character * 8);
    ImGui::TableSetupColumn("RATE", ImGuiTableColumnFlags_WidthFixed, character * 11);
    ImGui::TableSetupColumn("VOLUME", ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn("PAN", ImGuiTableColumnFlags_WidthFixed, character * 4);
    ImGui::TableSetupColumn("FILTER", ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn("REV", ImGuiTableColumnFlags_WidthFixed, character * 4);
    ImGui::TableSetupColumn("CHO", ImGuiTableColumnFlags_WidthFixed, character * 4);
    ImGui::TableSetupColumn("ENVELOPE", ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn("MODULATION", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableHeadersRow();

    for (int i = 0; i < EMU8000_VOICES; i++)
    {
        EMU8000::EMU8000_Voice& voice = state->voices[i];
        bool stream = (voice.control & 0x04) != 0;
        bool in_use = EMU8000::IsVoiceInUse(voice);
        bool released = (voice.envelope[EMU8000::EMU8000_DCYSUSV] & 0x8000) != 0;
        bool modulation_released = (voice.envelope[EMU8000::EMU8000_DCYSUS] & 0x8000) != 0;
        ImVec4 text = in_use ? white : gray;

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(in_use ? violet : gray, "%02d", i);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%06X", voice.address);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%06X", voice.loop_start);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%06X", voice.loop_end);
        ImGui::TableNextColumn();
        ImGui::TextColored(in_use ? orange : gray, "%.1f Hz", (double)voice.pitch * GDOX_AUDIO_SAMPLE_RATE / 0x4000);
        ImGui::TableNextColumn();

        if (voice.volume == 0)
            ImGui::TextColored(gray, "-inf dB");
        else
            ImGui::TextColored(text, "%.1f dB", 20.0 * log10(voice.volume / 65535.0));

        ImGui::TableNextColumn();
        ImGui::TextColored(text, "$%02X", voice.pan);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "$%04X Q%X", voice.cutoff, voice.control >> 4);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "$%02X", voice.reverb);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "$%02X", voice.chorus);
        ImGui::TableNextColumn();

        if (stream)
            ImGui::TextColored(yellow, "STREAM");
        else if (EMU8000::IsVoiceFM(voice))
            ImGui::TextColored(blue, "FM");
        else
            ImGui::TextColored(in_use ? green : gray, "%s", released ? "RELEASE" : k_stages[voice.volume_envelope.stage]);

        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%s", modulation_released ? "RELEASE" : k_stages[voice.modulation_envelope.stage]);
    }

    ImGui::EndTable();
}

void gui_debug_window_ultrasound(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(240, 160), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(775, 466), ImGuiCond_FirstUseEver);
    ImGui::Begin("Gravis UltraSound", &config_debug.show_ultrasound);

    Audio* audio = emu_get_core()->GetAudio();
    UltraSound* gus = audio->GetUltraSound();
    bool present = audio->HasGUS();
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_GUS);

    if (draw_mute_button("##gus_mute", muted, "Mute GUS"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_GUS, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##gus_mix", Audio::AUDIO_SOURCE_GUS, 1.0f / 32768.0f, ImVec2(100, 50));

    for (int i = 0; i < ULTRASOUND_VOICES; i++)
    {
        float output = present ? (float)gus->GetVoiceOutput(i) / 16384.0f : 0.0f;
        gus_history[i][gus_history_position] = CLAMP(output, -1.0f, 1.0f);
    }

    gus_history_position = (gus_history_position + 1) % k_gus_history;

    ImGui::PushFont(gui_default_font);
    ImGui::BeginDisabled(!present);
    ImGui::SameLine(0.0f, 16.0f);
    draw_gus_summary(gus);
    draw_gus_global(gus, present);
    draw_gus_voices(gus);
    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw_gus_summary(UltraSound* gus)
{
    UltraSound::UltraSound_State* state = gus->GetState();
    float character = ImGui::CalcTextSize("0").x;
    u8 status = gus->GetIRQStatus();

    if (!begin_audio_panel("##gus_summary", 4))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 20);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 13);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow();
    gui_debug_grid_label("VOICES");
    ImGui::TextColored(white, "%d", gus->GetActiveVoices());
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
    ImGui::TextColored(white, "%u Hz", gus->GetFrameRate());
    gui_debug_grid_label("STATUS 2X6");
    ImGui::TextColored(white, "$%02X", status);
    draw_audio_flag("DMA", (status & 0x80) != 0, yellow);
    draw_audio_flag("VOL", (status & 0x40) != 0, yellow);
    draw_audio_flag("WAVE", (status & 0x20) != 0, yellow);
    draw_audio_flag("TMR", (status & 0x0C) != 0, yellow);
    draw_audio_flag("MIDI", (status & 0x03) != 0, yellow);

    ImGui::TableNextRow();
    gui_debug_grid_label("RESET 4Ch");
    ImGui::TextColored(white, "$%02X", state->reset);
    draw_audio_flag("RUN", (state->reset & 0x01) != 0, green);
    draw_audio_flag("DAC", (state->reset & 0x02) != 0, green);
    draw_audio_flag("IRQ", (state->reset & 0x04) != 0, green);
    gui_debug_grid_label("VOICE IRQ 8Fh");
    ImGui::TextColored(state->voice_irq_latched ? yellow : gray, "$%02X", state->voice_irq);

    ImGui::TableNextRow();
    gui_debug_grid_label("MIX 2X0");
    ImGui::TextColored(white, "$%02X", state->mix_control);
    draw_audio_flag("OUT", gus->IsOutputEnabled(), green);
    draw_audio_flag("LATCH", (state->mix_control & 0x08) != 0, green);
    draw_audio_flag("IRQSEL", (state->mix_control & 0x40) != 0, yellow);
    gui_debug_grid_label("SELECT");
    ImGui::TextColored(white, "V%02d R$%02X", state->voice_select, state->register_select);

    end_audio_panel();
}

static void draw_gus_global(UltraSound* gus, bool present)
{
    static const int widths[6] = { 12, 30, 9, 26, 8, 15 };
    UltraSound::UltraSound_State* state = gus->GetState();
    float space = ImGui::CalcTextSize(" ").x;
    GDOX_Machine_Config config = emu_get_core()->GetMachineConfig();
    int midi_irq = (state->irq_latch & 0x40) != 0 ? gus->GetIRQ(0) : gus->GetIRQ(1);
    u32 dram_address = state->dram_address & (ULTRASOUND_DRAM_SIZE - 1);

    if (present)
        ImGui::TextColored(cyan, "GF1 AT 240h, IRQ %d, DMA %d", get_gus_irq(config), get_gus_dma(config));
    else
        ImGui::TextColored(cyan, "NO ULTRASOUND");

    ImGui::Separator();

    if (!ImGui::BeginTable("##gus_global", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    gui_debug_fixed_columns(widths, 6);

    for (int i = 0; i < 2; i++)
    {
        char label[16];
        snprintf(label, sizeof(label), "TIMER %d", i + 1);

        ImGui::TableNextRow();
        gui_debug_grid_label(label);
        ImGui::TextColored(white, "$%02X/$%02X", state->timer_count[i], state->timer_preload[i]);
        draw_audio_flag("RUN", (state->adlib_control & (1 << i)) != 0, green);
        draw_audio_flag("MASK", (state->adlib_control & (i == 0 ? 0x40 : 0x20)) != 0, yellow);
        draw_audio_flag("FLAG", (state->adlib_status & (i == 0 ? 0x40 : 0x20)) != 0, yellow);
        draw_audio_flag("IRQ", (state->timer_control & (i == 0 ? 0x04 : 0x08)) != 0, green);
        draw_audio_flag("PEND", state->timer_irq[i], yellow);

        if (i == 0)
        {
            gui_debug_grid_label("IRQ LATCH");
            ImGui::TextColored(white, "$%02X", state->irq_latch);
            draw_gus_channel("GF1", gus->GetIRQ(0));
            draw_gus_channel("MIDI", midi_irq);
            draw_audio_flag("COMBINE", (state->irq_latch & 0x40) != 0, green);
            gui_debug_grid_label("45h");
            ImGui::TextColored(white, "$%02X", state->timer_control);
        }
        else
        {
            gui_debug_grid_label("DMA LATCH");
            ImGui::TextColored(white, "$%02X", state->dma_latch);
            draw_gus_channel("DRAM", gus->GetDRAMChannel());
            draw_gus_channel("ADC", gus->GetADCChannel());
            draw_audio_flag("COMBINE", (state->dma_latch & 0x40) != 0, green);
            gui_debug_grid_label("ADLIB");
            ImGui::TextColored(white, "S$%02X C$%02X ST$%02X", state->adlib_select, state->adlib_control,
                state->adlib_status);
        }
    }

    ImGui::TableNextRow();
    gui_debug_grid_label("DRAM DMA 41h");
    ImGui::TextColored(white, "$%02X", state->dma_control);
    draw_audio_flag("RUN", (state->dma_control & 0x01) != 0, green);
    draw_audio_flag("READ", (state->dma_control & 0x02) != 0, blue);
    draw_audio_flag("16", (state->dma_control & 0x04) != 0, blue);
    draw_audio_flag("IRQ", (state->dma_control & 0x20) != 0, green);
    draw_audio_flag("INV", (state->dma_control & 0x80) != 0, green);
    draw_audio_flag("TC", state->dma_tc, yellow);
    gui_debug_grid_label("DMA 42h");
    ImGui::TextColored(white, "$%04X0", (state->dma_pointer >> 4) & 0xFFFF); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "PTR $%05X", state->dma_pointer & (ULTRASOUND_DRAM_SIZE - 1));
    gui_debug_grid_label("DRAM 43h");
    ImGui::TextColored(white, "$%05X", dram_address);

    ImGui::TableNextRow();
    gui_debug_grid_label("SAMPLING 49h");
    ImGui::TextColored(white, "$%02X", state->sample_control);
    draw_audio_flag("RUN", (state->sample_control & 0x01) != 0, green);
    draw_audio_flag("IRQ", (state->sample_control & 0x20) != 0, green);
    draw_audio_flag("TC", state->sample_tc, yellow);
    ImGui::SameLine(0.0f, space);
    ImGui::TextColored(white, "RATE $%02X", state->sample_rate);
    gui_debug_grid_label("MIDI");
    ImGui::TextColored(white, "$%02X", state->midi_control);
    draw_audio_flag("RESET", (state->midi_control & 0x03) == 0x03, yellow);
    draw_audio_flag("TXIRQ", (state->midi_control & 0x60) == 0x20, green);
    draw_audio_flag("RXIRQ", (state->midi_control & 0x80) != 0, green);
    gui_debug_grid_label("FIFO");
    ImGui::TextColored(state->midi_tx_clocks != 0 ? yellow : gray, "TX"); ImGui::SameLine(0.0f, space);
    ImGui::TextColored(state->midi_rx_full ? yellow : gray, "RX $%02X", state->midi_rx);

    ImGui::EndTable();
}

static void draw_gus_channel(const char* label, int channel)
{
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);

    if (channel > 0)
        ImGui::TextColored(white, "%s %d", label, channel);
    else
        ImGui::TextColored(gray, "%s --", label);
}

static void draw_gus_flag(const char* label, bool on)
{
    ImGui::TextColored(on ? green : gray, "%s", label);
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
}

static void draw_gus_irq_flag(bool enabled, bool pending)
{
    ImGui::TextColored(pending ? yellow : (enabled ? green : gray), "IR");
    ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x);
}

static void draw_gus_voices(UltraSound* gus)
{
    UltraSound::UltraSound_State* state = gus->GetState();
    float space = ImGui::CalcTextSize(" ").x;
    float character = ImGui::CalcTextSize("0").x;
    int active = gus->GetActiveVoices();
    double frame_rate = (double)gus->GetFrameRate();
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;

    ImGui::NewLine();
    ImGui::TextColored(cyan, "VOICES");
    ImGui::Separator();

    if (!ImGui::BeginTable("##gus_voices", 10, flags))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("V", ImGuiTableColumnFlags_WidthFixed, character * 3);
    ImGui::TableSetupColumn("ADDRESS", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("START", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("END", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("RATE", ImGuiTableColumnFlags_WidthFixed, character * 10);
    ImGui::TableSetupColumn("VOLUME", ImGuiTableColumnFlags_WidthFixed, character * 9);
    ImGui::TableSetupColumn("PAN", ImGuiTableColumnFlags_WidthFixed, character * 3);
    ImGui::TableSetupColumn("WAVE", ImGuiTableColumnFlags_WidthFixed, character * 18);
    ImGui::TableSetupColumn("RAMP", ImGuiTableColumnFlags_WidthFixed, character * 15);
    ImGui::TableSetupColumn("SCOPE", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    for (int i = 0; i < ULTRASOUND_VOICES; i++)
    {
        UltraSound::UltraSound_Voice& voice = state->voices[i];
        bool in_use = i < active;
        bool wave_run = (voice.control & 0x03) == 0;
        bool ramp_run = (voice.volume_control & 0x03) == 0;
        int level = voice.volume >> 4;
        float db = (float)(level - 4095) * k_gus_db_per_step;
        ImVec4 text = in_use ? white : gray;

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(in_use ? violet : gray, "%02d", i);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%05X.%03X", (voice.address >> 9) & 0xFFFFF, voice.address & 0x1FF);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%05X.%03X", (voice.start >> 9) & 0xFFFFF, voice.start & 0x1FF);
        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%05X.%03X", (voice.end >> 9) & 0xFFFFF, voice.end & 0x1FF);
        ImGui::TableNextColumn();
        ImGui::TextColored(wave_run && in_use ? orange : gray, "%.1f Hz",
            (double)voice.frequency / 1024.0 * frame_rate);
        ImGui::TableNextColumn();

        if (level == 0)
            ImGui::TextColored(gray, "-inf dB");
        else
            ImGui::TextColored(text, "%.1f dB", db);

        ImGui::TableNextColumn();
        ImGui::TextColored(text, "%X", voice.pan & 0x0F);
        ImGui::TableNextColumn();
        u8 control = voice.control;
        u8 ramp = voice.volume_control;
        ImGui::TextColored(wave_run && in_use ? green : gray, "%s", wave_run ? "RUN" : "STOP");
        ImGui::SameLine(0.0f, space);
        ImGui::TextColored((control & 0x04) != 0 ? blue : gray, "%s", (control & 0x04) != 0 ? "16" : "8");
        ImGui::SameLine(0.0f, space);
        draw_gus_flag("LP", (control & 0x08) != 0);
        draw_gus_flag("BI", (control & 0x10) != 0);
        draw_gus_irq_flag((control & 0x20) != 0, (control & 0x80) != 0);
        ImGui::TextColored((control & 0x40) != 0 ? yellow : gray, "%s", (control & 0x40) != 0 ? "<" : ">");
        ImGui::TableNextColumn();
        ImGui::TextColored(ramp_run && in_use ? green : gray, "%s", ramp_run ? ((ramp & 0x40) != 0 ? "DN" : "UP") : "--");
        ImGui::SameLine(0.0f, space);
        draw_gus_flag("LP", (ramp & 0x08) != 0);
        draw_gus_flag("BI", (ramp & 0x10) != 0);
        draw_gus_irq_flag((ramp & 0x20) != 0, (ramp & 0x80) != 0);
        ImGui::TextColored(text, "$%02X", voice.ramp_rate);
        ImGui::TableNextColumn();

        char id[16];
        snprintf(id, sizeof(id), "##gus_scope%d", i);
        ImGui::PushStyleColor(ImGuiCol_PlotLines, in_use ? accent : gray);
        ImGui::PlotLines(id, gus_history[i], k_gus_history, gus_history_position, NULL, -1.0f, 1.0f,
            ImVec2(-FLT_MIN, character * 1.4f));
        ImGui::PopStyleColor();
    }

    ImGui::EndTable();
}

void gui_debug_window_sound_control(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(125, 175), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(200, 145), ImGuiCond_FirstUseEver);
    ImGui::Begin("Sound Control", &config_debug.show_sound_control);

    ImGui::PushFont(gui_default_font);

    Audio* audio = emu_get_core()->GetAudio();
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;

    ImGui::TextColored(cyan, "DEBUGGER MUTES"); ImGui::Separator();

    ImGui::PopFont();

    static const char* sources[Audio::AUDIO_SOURCE_COUNT] = { "FM", "PCM", "CD-DA", "Buzzer", "GUS", "DSS", "MIDI", "AWE32" };

    if (ImGui::BeginTable("##debugger_mutes", 2, flags))
    {
        ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0").x * 11);

        for (int i = 0; i < Audio::AUDIO_SOURCE_COUNT; i++)
        {
            bool muted = audio->IsSourceMuted(i);

            ImGui::TableNextColumn();

            if (ImGui::Checkbox(sources[i], &muted))
                audio->SetSourceMute(i, muted);
        }

        ImGui::EndTable();
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

void gui_debug_window_cdrom_audio(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(166, 242), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(469, 279), ImGuiCond_FirstUseEver);
    ImGui::Begin("CD Audio", &config_debug.show_cdrom_audio);

    GeardoxCore* core = emu_get_core();
    Audio* audio = core->GetAudio();
    IdeCdRom* drive = core->GetCDROM();
    bool attached = IsValidPointer(drive) && drive->IsAttached();
    bool muted = audio->IsSourceMuted(Audio::AUDIO_SOURCE_CDDA);

    if (draw_mute_button("##cdda_mute", muted, "Mute CD-DA"))
        audio->SetSourceMute(Audio::AUDIO_SOURCE_CDDA, !muted);

    ImGui::SameLine();
    draw_stereo_scope("##cdda_mix", Audio::AUDIO_SOURCE_CDDA, 1.0f / 32768.0f, ImVec2(100, 50));

    ImGui::PushFont(gui_default_font);
    ImGui::BeginDisabled(!attached);
    ImGui::SameLine(0.0f, 16.0f);
    draw_cdda_status(core);
    draw_cdda_playback(core, attached ? drive : NULL);
    draw_cdda_position(core, attached ? drive : NULL);
    ImGui::EndDisabled();
    ImGui::PopFont();

    ImGui::End();
    ImGui::PopStyleVar();
}

static s32 get_cdda_track(GeardoxCore* core)
{
    CdRomMedia* media = core->GetCDROMMedia();
    CdRomAudio::CdRomAudio_State* state = core->GetCDROMAudio()->GetState();

    if (emu_is_media_loading() || !media->IsReady() || (state->play_state == CdRomAudio::CDROM_AUDIO_IDLE))
        return -1;

    return media->FindTrackFromLBA(state->current_lba, true);
}

static void draw_cdda_status(GeardoxCore* core)
{
    CdRomMedia* media = core->GetCDROMMedia();
    CdRomAudio::CdRomAudio_State* state = core->GetCDROMAudio()->GetState();
    float character = ImGui::CalcTextSize("0").x;
    bool active = state->play_state != CdRomAudio::CDROM_AUDIO_IDLE;
    s32 track = get_cdda_track(core);
    u32 length = active ? state->end_lba - MIN(state->start_lba, state->end_lba) : 0;
    u32 elapsed = active ? MIN(state->current_lba - MIN(state->current_lba, state->start_lba), length) : 0;
    float progress = length != 0 ? (float)elapsed / (float)length : 0.0f;
    GDOX_CdRomMSF done;
    GDOX_CdRomMSF total;
    char overlay[32];

    LbaToMsf(elapsed, &done);
    LbaToMsf(length, &total);

    if (active)
        snprintf(overlay, sizeof(overlay), "%02u:%02u:%02u / %02u:%02u:%02u", done.minutes, done.seconds, done.frames,
            total.minutes, total.seconds, total.frames);
    else
        snprintf(overlay, sizeof(overlay), "--");

    if (!begin_audio_panel("##cdda_status", 2))
        return;

    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthFixed, character * 6);
    ImGui::TableSetupColumn(NULL, ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow();
    gui_debug_grid_label("STATE");
    ImGui::TextColored(active ? blue : gray, "%-7s", k_debug_cdda_play_states[state->play_state % 3]);
    draw_audio_flag("REPEAT", active && state->repeat, green);
    draw_audio_flag("SEEK", active && (state->seek_samples > 0), yellow);

    ImGui::TableNextRow();
    gui_debug_grid_label("TRACK");

    if (track >= 0)
    {
        const CdRomImage::Track& info = media->GetTracks()[track];
        ImGui::TextColored(orange, "%02d", track + 1);
        draw_audio_flag(TrackTypeName(info.type), true, info.type == GDOX_CDROM_AUDIO_TRACK ? green : yellow);
        draw_audio_flag("EMPHASIS", (info.control_flags & k_cdrom_control_pre_emphasis) != 0, yellow);
    }
    else
    {
        ImGui::TextColored(gray, "--");
        draw_audio_flag("EMPHASIS", false, yellow);
    }

    ImGui::TableNextRow();
    gui_debug_grid_label("RANGE");
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, active ? green : gray);
    ImGui::ProgressBar(progress, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), overlay);
    ImGui::PopStyleColor();

    end_audio_panel();
}

static void draw_cdda_playback(GeardoxCore* core, IdeCdRom* drive)
{
    CdRomMedia* media = core->GetCDROMMedia();
    CdRomAudio::CdRomAudio_State* state = core->GetCDROMAudio()->GetState();
    bool active = state->play_state != CdRomAudio::CDROM_AUDIO_IDLE;
    bool playing = state->play_state == CdRomAudio::CDROM_AUDIO_PLAYING;
    double seek = (double)state->seek_samples * 1000.0 / GDOX_AUDIO_SAMPLE_RATE;
    double loop = (double)state->loop_samples * 1000.0 / GDOX_AUDIO_SAMPLE_RATE;
    SoundBlaster* blaster = core->GetAudio()->GetSoundBlaster();
    s32 gains[4] = { 0, 0, 0, 0 };
    bool gain = false;

    if (IsValidPointer(drive))
        drive->GetAudioGains(gains);

    for (int i = 0; i < 4; i++)
        gain = gain || ((((s64)gains[i] * blaster->GetGain(SoundBlaster::SOUND_BLASTER_SOURCE_CD, i >= 2)) >> 15) != 0);

    ImGui::TextColored(cyan, "%s", IsValidPointer(drive) ? "PLAYBACK" : "NO CD-ROM DRIVE");
    ImGui::Separator();

    if (!ImGui::BeginTable("##cdda_playback", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
        return;

    setup_audio_columns();

    ImGui::TableNextRow();
    gui_debug_grid_label("OUTPUT");

    if (active && (state->seek_samples > 0))
        ImGui::TextColored(yellow, "SEEKING");
    else if (!playing)
        ImGui::TextColored(gray, "SILENT");
    else if (emu_is_media_loading() || !media->IsPlayableAudioSector(state->current_lba))
        ImGui::TextColored(orange, "NO AUDIO");
    else if (!gain)
        ImGui::TextColored(orange, "ZERO GAIN");
    else if (core->GetAudio()->IsSourceMuted(Audio::AUDIO_SOURCE_CDDA) || emu_audio_get_mute(GDOX_AUDIO_LEVEL_CDDA) ||
        emu_audio_get_mute(GDOX_AUDIO_LEVEL_MASTER) || (emu_audio_get_volume(GDOX_AUDIO_LEVEL_CDDA) <= 0.0f) ||
        (emu_audio_get_volume(GDOX_AUDIO_LEVEL_MASTER) <= 0.0f))
        ImGui::TextColored(orange, "MUTED");
    else
        ImGui::TextColored(green, "AUDIBLE");

    gui_debug_grid_label("SAMPLE");
    ImGui::TextColored(playing ? white : gray, "%u/%d", state->current_sample, CDROM_AUDIO_SECTOR_SAMPLES);
    gui_debug_grid_label("SEEK");
    ImGui::TextColored(active && (state->seek_samples > 0) ? yellow : gray, "%.1f ms", seek);

    ImGui::TableNextRow();
    gui_debug_grid_label("STATUS");

    if (IsValidPointer(drive))
    {
        u8 status = drive->PeekAudioStatus();
        ImGui::TextColored(status != IDE_CDROM_AUDIO_NONE ? white : gray, "%s", GetCdRomAudioStatusName(status));
    }
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("SOTC");

    if (IsValidPointer(drive))
        draw_switch(drive->GetState()->sotc);
    else
        ImGui::TextColored(gray, "--");

    gui_debug_grid_label("LOOP");
    ImGui::TextColored(active && state->repeat ? white : gray, "%.1f ms", loop);

    ImGui::EndTable();
}

static void draw_cdda_position(GeardoxCore* core, IdeCdRom* drive)
{
    static const char* const k_rows[3] = { "START", "STOP", "CURRENT" };
    CdRomMedia* media = core->GetCDROMMedia();
    CdRomAudio::CdRomAudio_State* state = core->GetCDROMAudio()->GetState();
    SoundBlaster* blaster = core->GetAudio()->GetSoundBlaster();
    bool active = state->play_state != CdRomAudio::CDROM_AUDIO_IDLE;
    u32 values[3] = { state->start_lba, state->end_lba, state->current_lba };
    s32 track = get_cdda_track(core);
    u32 track_start = track >= 0 ? media->GetTracks()[track].start_lba : 0;
    float character = ImGui::CalcTextSize("0").x;
    float offset = ImGui::GetCursorPosX() + (character * 25.0f) + (ImGui::GetStyle().CellPadding.x * 6.0f) + 24.0f;
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX;
    s32 gains[4] = { 0, 0, 0, 0 };

    if (IsValidPointer(drive))
        drive->GetAudioGains(gains);

    ImGui::NewLine();
    ImGui::TextColored(cyan, "POSITION");
    ImGui::SameLine(offset);
    ImGui::TextColored(cyan, "DRIVE PORTS");
    ImGui::Separator();

    if (ImGui::BeginTable("##cdda_position", 3, flags))
    {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableSetupColumn("LBA", ImGuiTableColumnFlags_WidthFixed, character * 7);
        ImGui::TableSetupColumn("MSF", ImGuiTableColumnFlags_WidthFixed, character * 9);
        ImGui::TableHeadersRow();

        for (int i = 0; i < 3; i++)
        {
            ImGui::TableNextRow();
            gui_debug_grid_label(k_rows[i]);
            gui_debug_draw_cd_position(values[i], 150, active);
        }

        ImGui::TableNextRow();
        gui_debug_grid_label("TRACK POS");

        if ((track >= 0) && (state->current_lba < track_start))
        {
            GDOX_CdRomMSF pregap;
            LbaToMsf(track_start - state->current_lba, &pregap);
            ImGui::TextColored(yellow, "-%u", track_start - state->current_lba);
            ImGui::TableNextColumn();
            ImGui::TextColored(yellow, "-%02u:%02u:%02u", pregap.minutes, pregap.seconds, pregap.frames);
        }
        else
            gui_debug_draw_cd_position(state->current_lba - MIN(state->current_lba, track_start), 0, track >= 0);

        ImGui::EndTable();
    }

    ImGui::SameLine(offset);

    if (ImGui::BeginTable("##cdda_ports", 4, flags))
    {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, character * 7);
        ImGui::TableSetupColumn("DISC L", ImGuiTableColumnFlags_WidthFixed, character * 6);
        ImGui::TableSetupColumn("DISC R", ImGuiTableColumnFlags_WidthFixed, character * 6);
        ImGui::TableSetupColumn("CARD", ImGuiTableColumnFlags_WidthFixed, character * 5);
        ImGui::TableHeadersRow();

        for (int i = 0; i < 2; i++)
        {
            char label[8];
            snprintf(label, sizeof(label), "PORT %d", i);

            ImGui::TableNextRow();
            gui_debug_grid_label(label);
            draw_cdda_gain(IsValidPointer(drive), gains[i * 2]);
            ImGui::TableNextColumn();
            draw_cdda_gain(IsValidPointer(drive), gains[(i * 2) + 1]);
            ImGui::TableNextColumn();
            draw_cdda_gain(true, blaster->GetGain(SoundBlaster::SOUND_BLASTER_SOURCE_CD, i == 1));
        }

        ImGui::EndTable();
    }
}

static void draw_cdda_gain(bool present, s32 gain)
{
    if (present)
        ImGui::TextColored(gain != 0 ? white : gray, "%.2f", (double)gain / 32768.0);
    else
        ImGui::TextColored(gray, "--");
}

static void draw_scope(const char* id, const s16* data, int stride, int count, float scale, ImVec2 size, const ImVec4& color)
{
    count = MIN(count, GDOX_AUDIO_BUFFER_SIZE / 2);

    for (int i = 0; i < count; i++)
        scope_buffer[i] = CLAMP((float)data[i * stride] * scale, -1.0f, 1.0f);

    // A fixed density keeps the wave shape at any scope width, wider scopes just show more samples
    int window = CLAMP((int)(size.x * k_scope_samples_per_pixel), 1, MAX(count, 1));
    int half = window / 2;
    int trigger = half;

    for (int i = MAX(half, 1); i + window - half <= count; i++)
    {
        if (scope_buffer[i - 1] < 0.0f && scope_buffer[i] >= 0.0f)
        {
            trigger = i;
            break;
        }
    }

    int x_min = trigger - half;
    int x_max = x_min + window;
    ImPlotAxisFlags flags = ImPlotAxisFlags_NoGridLines | ImPlotAxisFlags_NoTickLabels | ImPlotAxisFlags_NoLabel |
        ImPlotAxisFlags_NoHighlight | ImPlotAxisFlags_Lock | ImPlotAxisFlags_NoTickMarks;
    ImPlotSpec spec;
    spec.LineColor = color;
    spec.LineWeight = 1.0f;

    ImPlot::PushStyleVar(ImPlotStyleVar_PlotPadding, ImVec2(1, 1));

    if (ImPlot::BeginPlot(id, size, ImPlotFlags_CanvasOnly))
    {
        ImPlot::SetupAxes("x", "y", flags, flags);
        ImPlot::SetupAxesLimits(x_min, x_max, -1.0f, 1.0f, ImPlotCond_Always);

        if (count > 0)
            ImPlot::PlotLine("Wave", scope_buffer, count, 1.0, 0.0, spec);

        ImPlot::EndPlot();
    }

    ImPlot::PopStyleVar();
}

static void draw_stereo_scope(const char* id, int source, float scale, ImVec2 size)
{
    Audio* audio = emu_get_core()->GetAudio();
    const s16* buffer = audio->GetSourceBuffer(source);
    int count = audio->GetFrameSamples() / 2;
    char left_id[32];
    char right_id[32];
    snprintf(left_id, sizeof(left_id), "%s_left", id);
    snprintf(right_id, sizeof(right_id), "%s_right", id);

    draw_scope(left_id, buffer, 2, count, scale, size, accent);
    ImGui::SameLine();
    draw_scope(right_id, buffer + 1, 2, count, scale, size, accent);
}

static bool draw_mute_button(const char* id, bool muted, const char* tooltip)
{
    char label[48];
    snprintf(label, sizeof(label), "%s%s", muted ? ICON_MD_MUSIC_OFF : ICON_MD_MUSIC_NOTE, id);

    ImGui::PushFont(gui_material_icons_font);
    ImGui::PushStyleColor(ImGuiCol_Text, muted ? mid_gray : white);
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor();
    ImGui::PopFont();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::PushFont(gui_roboto_font);
        ImGui::SetTooltip("%s", tooltip);
        ImGui::PopFont();
    }

    return pressed;
}

static bool draw_solo_button(const char* id, bool solo)
{
    char label[48];
    snprintf(label, sizeof(label), "%s%s", ICON_MD_STAR, id);

    ImGui::PushFont(gui_material_icons_font);
    ImGui::PushStyleColor(ImGuiCol_Text, solo ? yellow : white);
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor();
    ImGui::PopFont();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::PushFont(gui_roboto_font);
        ImGui::SetTooltip("Solo Channel");
        ImGui::PopFont();
    }

    return pressed;
}
