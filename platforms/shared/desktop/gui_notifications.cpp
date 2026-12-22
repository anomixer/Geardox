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

#define GUI_NOTIFICATIONS_IMPORT
#include "gui_notifications.h"

#include <string.h>
#include <math.h>
#include <float.h>
#include <deque>
#include <string>
#include <time.h>
#include "imgui_internal.h"
#include "gui.h"
#include "gui_colors.h"
#include "config.h"
#include "emu.h"
#include "game_focus.h"

#define GUI_NOTIFICATION_COUNT 3
#define GUI_NOTIFICATION_HISTORY_COUNT 50

struct Notification
{
    gui_NotificationType type;
    char icon[8];
    char message[256];
    char detail[4096];
    char tag[32];
    Uint64 start;
    Uint64 end;
    Uint64 duration;
    Uint64 paused;
    SDL_WindowID window;
    ImVec2 min;
    ImVec2 max;
};

struct NotificationRecord
{
    gui_NotificationType type;
    char timestamp[9];
    std::string message;
    std::string detail;
};

static const Uint64 k_notification_long = 7000;
static const Uint64 k_notification_warning = 8000;
static const Uint64 k_notification_error = 10000;
static const Uint64 k_notification_short = 2000;
static const Uint64 k_notification_blink = 500;
static const char* const k_notification_icons[4] = { ICON_MD_INFO, ICON_MD_CHECK_CIRCLE, ICON_MD_WARNING, ICON_MD_ERROR };
static const float k_notification_fade_in = 150.0f;
static const float k_notification_fade_out = 300.0f;
static const Uint64 k_notification_collapse = 150;
static const float k_notification_margin = 12.0f;
static const float k_notification_spacing = 8.0f;
static const float k_notification_rounding = 8.0f;
static const float k_notification_icon_spacing = 10.0f;
static const float k_notification_detail_spacing = 3.0f;
static const float k_notification_detail_scale = 0.88f;
static const float k_notification_max_width = 560.0f;
static const ImVec2 k_notification_padding = ImVec2(14.0f, 9.0f);

static std::deque<Notification> notifications;
static std::deque<NotificationRecord> history;
static bool open_history = false;
static bool history_visible = false;
static bool output_rendered = false;

static Uint64 get_duration(gui_NotificationType type, gui_NotificationDuration duration, const char* detail);
static int find_notification(gui_NotificationType type, const char* message, const char* detail, const char* tag);
static void remove_expired(Uint64 now);
static void copy_text(char* dest, const char* src, size_t dest_size, bool lines);
static float ease(float t);
static ImVec4 type_color(gui_NotificationType type);
static void draw(ImDrawList* draw_list, ImGuiViewport* viewport, const ImVec2& min, const ImVec2& max);
static void draw_history(void);

static int visible_count(void)
{
    return MIN((int)notifications.size(), GUI_NOTIFICATION_COUNT);
}

static int priority(gui_NotificationType type)
{
    if (type == gui_NotificationError)
        return 2;
    if (type == gui_NotificationWarning)
        return 1;
    return 0;
}

static void suspend_notification(Notification& n, Uint64 now)
{
    n.window = 0;
    if (n.end > now && !n.paused)
        n.paused = now;
}

static void show_notification(Notification& n, Uint64 now)
{
    n.window = 0;
    if (!n.end)
    {
        n.start = now;
        n.end = now + n.duration;
    }
    else if (n.paused)
    {
        n.end += now - n.paused;
        n.paused = 0;
    }
}

static void record_notification(const Notification& n)
{
    if (history.size() >= GUI_NOTIFICATION_HISTORY_COUNT)
        history.pop_back();

    history.emplace_front();
    NotificationRecord& record = history.front();
    record.type = n.type;
    record.message = n.message;
    record.detail = n.detail;

    struct tm local;
    if (!get_host_time(time(NULL), false, &local) ||
        !strftime(record.timestamp, sizeof(record.timestamp), "%H:%M:%S", &local))
        memcpy(record.timestamp, "--:--:--", sizeof(record.timestamp));
}

void gui_notify(gui_NotificationType type, const char* icon, const char* message, const char* detail, const char* tag,
    gui_NotificationDuration duration)
{
    if (message == NULL)
        return;

    if (!config_emulator.show_notifications && (type == gui_NotificationInfo || type == gui_NotificationSuccess))
        return;

    Uint64 now = SDL_GetTicks();
    int index = find_notification(type, message, detail, tag);
    if (index >= 0)
    {
        const Notification& n = notifications[index];
        if (priority(n.type) != priority(type) || (n.end && !n.paused && now >= n.end))
        {
            notifications.erase(notifications.begin() + index);
            index = -1;
        }
    }

    bool changed = index < 0 || notifications[index].type != type ||
        strcmp(notifications[index].message, message) != 0 ||
        strcmp(notifications[index].detail, detail ? detail : "") != 0;

    if (index < 0)
    {
        index = (int)notifications.size();
        while (index > 0 && priority(notifications[index - 1].type) < priority(type))
            index--;

        notifications.insert(notifications.begin() + index, Notification());
        if (index < GUI_NOTIFICATION_COUNT && notifications.size() > GUI_NOTIFICATION_COUNT)
            suspend_notification(notifications[GUI_NOTIFICATION_COUNT], now);
    }

    Notification* notification = &notifications[index];
    notification->type = type;
    notification->duration = get_duration(type, duration, detail);
    if (notification->end)
    {
        notification->end = now + notification->duration;
        if (notification->paused)
            notification->paused = now;
    }
    copy_text(notification->icon, (icon != NULL) ? icon : k_notification_icons[type], sizeof(notification->icon), false);
    copy_text(notification->message, message, sizeof(notification->message), false);
    copy_text(notification->detail, (detail != NULL) ? detail : "", sizeof(notification->detail), true);
    copy_text(notification->tag, (tag != NULL) ? tag : "", sizeof(notification->tag), false);

    if (changed || history.empty())
        record_notification(*notification);
}

void gui_notifications_open_history(void)
{
    open_history = true;
}

static bool can_interact(void)
{
    bool guest_mouse = gui_main_window_hovered && (gui_main_window_focused || !config_debug.debug) &&
        emu_has_pointer() && !emu_is_paused();
    return !guest_mouse && !gui_in_use && !gui_dialog_in_use && !game_focus_pointer_captured() &&
        !emu_key_mapper_is_open() && !emu_virtual_keyboard_is_open();
}

bool gui_notifications_hovered(void)
{
    for (int i = 0; i < visible_count(); i++)
    {
        if (notifications[i].window && notifications[i].paused)
            return can_interact();
    }

    return false;
}

bool gui_notifications_mouse_down(const SDL_MouseButtonEvent& event)
{
    if (notifications.empty() || event.button != SDL_BUTTON_LEFT || !can_interact())
        return false;

    Uint64 now = SDL_GetTicks();
    for (int i = visible_count() - 1; i >= 0; i--)
    {
        Notification& n = notifications[i];
        if (n.window && n.window == event.windowID && event.x >= n.min.x && event.x < n.max.x &&
            event.y >= n.min.y && event.y < n.max.y && (n.paused || now < n.end))
        {
            n.end = now;
            n.paused = 0;
            n.window = 0;
            return true;
        }
    }

    return false;
}

void gui_notifications_render_output(const ImVec2& min, const ImVec2& max)
{
    output_rendered = true;

    if (!notifications.empty() && !open_history && !history_visible)
        draw(ImGui::GetWindowDrawList(), ImGui::GetWindowViewport(), min, max);
}

void gui_notifications_render(void)
{
    draw_history();

    history_visible = ImGui::IsPopupOpen("Notification History");
    if (history_visible)
    {
        Uint64 now = SDL_GetTicks();
        for (int i = 0; i < visible_count(); i++)
            suspend_notification(notifications[i], now);
    }
    else if (!notifications.empty() && !output_rendered)
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        draw(ImGui::GetForegroundDrawList(viewport), viewport, viewport->WorkPos, viewport->WorkPos + viewport->WorkSize);
    }

    output_rendered = false;
    remove_expired(SDL_GetTicks());
}

static void remove_expired(Uint64 now)
{
    if (!config_emulator.show_notifications)
    {
        while (!notifications.empty() && priority(notifications.back().type) == 0)
            notifications.pop_back();
    }

    for (int i = visible_count() - 1; i >= 0; i--)
    {
        if (notifications[i].end && !notifications[i].paused && now >= notifications[i].end + k_notification_collapse)
            notifications.erase(notifications.begin() + i);
    }
}

static Uint64 get_duration(gui_NotificationType type, gui_NotificationDuration duration, const char* detail)
{
    Uint64 milliseconds = (Uint64)config_emulator.notification_duration * 1000;
    if (type == gui_NotificationError)
        return MAX(milliseconds, k_notification_error);
    if (type == gui_NotificationWarning)
        return MAX(milliseconds, k_notification_warning);
    if (duration == gui_NotificationDurationBlink)
        return k_notification_blink;
    if (duration == gui_NotificationDurationShort)
        return k_notification_short;
    if (duration == gui_NotificationDurationLong)
        return MAX(milliseconds, k_notification_long);

    if (detail && *detail)
    {
        Uint64 extra = 1000;
        for (const char* c = detail; *c && extra < 3000; c++)
        {
            if (*c == '\n')
                extra += 1000;
        }
        milliseconds += extra;
    }

    return milliseconds;
}

static int find_notification(gui_NotificationType type, const char* message, const char* detail, const char* tag)
{
    for (int i = 0; i < (int)notifications.size(); i++)
    {
        const Notification& n = notifications[i];
        if (tag && tag[0])
        {
            if (strcmp(n.tag, tag) == 0)
                return i;
        }
        else if (!n.tag[0] && n.type == type && strcmp(n.message, message) == 0 &&
            strcmp(n.detail, detail ? detail : "") == 0)
            return i;
    }

    return -1;
}

static void copy_text(char* dest, const char* src, size_t dest_size, bool lines)
{
    size_t length = strlen(src);

    if (length >= dest_size)
    {
        length = dest_size - 1;

        while (length > 0 && (src[length] & 0xC0) == 0x80)
            length--;
    }

    for (size_t i = 0; i < length; i++)
        dest[i] = ((src[i] == '\n' && !lines) || src[i] == '\r' || src[i] == '\t') ? ' ' : src[i];

    dest[length] = 0;
}

static float ease(float t)
{
    if (t <= 0.0f)
        return 0.0f;

    if (t >= 1.0f)
        return 1.0f;

    float inverse = 1.0f - t;
    return 1.0f - (inverse * inverse * inverse);
}

static ImVec4 type_color(gui_NotificationType type)
{
    switch (type)
    {
    case gui_NotificationSuccess:
        return green;
    case gui_NotificationWarning:
        return amber;
    case gui_NotificationError:
        return red;
    default:
        return accent;
    }
}

static ImVec4 detail_color(void)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    return ImLerp(style.Colors[ImGuiCol_TextDisabled], style.Colors[ImGuiCol_Text], 0.60f);
}

static void draw_history(void)
{
    const char* title = "Notification History";
    if (open_history)
    {
        open_history = false;
        ImGui::OpenPopup(title);
    }

    if (!ImGui::IsPopupOpen(title))
        return;

    gui_center_next_window();
    float font = ImGui::GetFontSize();
    ImVec2 space = ImGui::GetMainViewport()->WorkSize;
    ImVec2 size(MIN(42 * font, 0.92f * space.x), MIN(23 * font, 0.85f * space.y));
    ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    bool open = true;
    if (!ImGui::BeginPopupModal(title, &open, ImGuiWindowFlags_NoSavedSettings))
        return;

    gui_in_use = true;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();

    ImGui::BeginDisabled(history.empty());
    if (ImGui::Button("Clear history"))
        history.clear();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%d / %d this session", (int)history.size(), GUI_NOTIFICATION_HISTORY_COUNT);

    if (history.empty())
        ImGui::TextDisabled("No notifications yet.");
    else
    {
        bool appearing = ImGui::IsWindowAppearing();
        int flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter |
            ImGuiTableFlags_NoSavedSettings;
        if (ImGui::BeginTable("##history", 3, flags, ImGui::GetContentRegionAvail()))
        {
            if (appearing)
                ImGui::SetScrollY(0.0f);
            static const char* const types[] = { "Info", "Success", "Warning", "Error" };
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00:00:00").x);
            ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Warning").x);
            ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            for (size_t i = 0; i < history.size(); i++)
            {
                const NotificationRecord& record = history[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(record.timestamp);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(type_color(record.type), "%s", types[record.type]);
                ImGui::TableSetColumnIndex(2);
                ImGui::TextWrapped("%s", record.message.c_str());
                if (!record.detail.empty())
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, detail_color());
                    ImGui::TextWrapped("%s", record.detail.c_str());
                    ImGui::PopStyleColor();
                }
            }

            ImGui::EndTable();
        }
    }

    ImGui::EndPopup();
}

static void draw(ImDrawList* draw_list, ImGuiViewport* viewport, const ImVec2& min, const ImVec2& max)
{
    ImGui::PushFont(gui_roboto_font);

    ImFont* font = ImGui::GetFont();
    float font_size = ImGui::GetFontSize();
    float detail_size = font_size * k_notification_detail_scale;
    float icon_width = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, ICON_MD_INFO).x;
    float max_width = fminf(max.x - min.x - (k_notification_margin * 2.0f), k_notification_max_width);
    float text_width = max_width - (k_notification_padding.x * 2.0f) - icon_width - k_notification_icon_spacing;

    Uint64 now = SDL_GetTicks();
    if (text_width < font_size * 3.0f)
    {
        for (int i = 0; i < visible_count(); i++)
            suspend_notification(notifications[i], now);
        ImGui::PopFont();
        return;
    }

    const ImGuiStyle& style = ImGui::GetStyle();
    float bottom = max.y - k_notification_margin;

    draw_list->PushClipRect(min, max, true);
    SDL_WindowID window = (SDL_WindowID)(intptr_t)viewport->PlatformHandle;
    SDL_Window* host = SDL_GetWindowFromID(window);
    int w = 0;
    int h = 0;
    bool interactive = host && SDL_GetWindowSize(host, &w, &h) && viewport->Size.x > 0 && viewport->Size.y > 0 &&
        SDL_GetMouseFocus() == host && (!output_rendered || gui_main_window_hovered) && can_interact();
    ImVec2 scale = interactive ? ImVec2(w / viewport->Size.x, h / viewport->Size.y) : ImVec2(1, 1);

    float available = max.y - min.y - 2 * k_notification_margin;
    for (int i = 0; i < visible_count(); i++)
    {
        Notification* notification = &notifications[i];
        bool has_detail = notification->detail[0] != 0;
        ImVec2 message_size = font->CalcTextSizeA(font_size, FLT_MAX, text_width, notification->message);
        ImVec2 detail_text_size = ImVec2(0.0f, 0.0f);
        float content_width = message_size.x;
        float height = (k_notification_padding.y * 2.0f) + message_size.y;

        if (has_detail)
        {
            detail_text_size = font->CalcTextSizeA(detail_size, FLT_MAX, text_width, notification->detail);
            content_width = fmaxf(content_width, detail_text_size.x);
            height += k_notification_detail_spacing + detail_text_size.y;
        }

        if (i > 0 && height > available)
        {
            for (int j = i; j < visible_count(); j++)
                suspend_notification(notifications[j], now);
            break;
        }

        available -= height + k_notification_spacing;
        show_notification(*notification, now);
        float width = (k_notification_padding.x * 2.0f) + icon_width + k_notification_icon_spacing + content_width;
        float appear = ease((float)(now - notification->start) / k_notification_fade_in);
        float remaining = (float)((Sint64)notification->end - (Sint64)now);
        float alpha = appear * fminf(fmaxf(remaining / k_notification_fade_out, 0.0f), 1.0f);
        float collapse = 1.0f;

        if (now > notification->end)
            collapse = 1.0f - ease((float)(now - notification->end) / (float)k_notification_collapse);

        float top = bottom - height + ((1.0f - appear) * (height + k_notification_spacing));
        bottom -= (height + k_notification_spacing) * appear * collapse;

        if (alpha <= 0.0f)
            continue;

        ImVec2 box_min(roundf(min.x + k_notification_margin), roundf(top));
        ImVec2 box_max(box_min.x + roundf(width), box_min.y + roundf(height));
        if (interactive)
        {
            ImVec2 hit_min = ImMax(box_min, draw_list->GetClipRectMin());
            ImVec2 hit_max = ImMin(box_max, draw_list->GetClipRectMax());
            notification->min = (hit_min - viewport->Pos) * scale;
            notification->max = (hit_max - viewport->Pos) * scale;
            notification->window = window;
            if (ImGui::IsMouseHoveringRect(hit_min, hit_max, false))
            {
                notification->paused = now;
                alpha = appear;
            }
        }

        ImVec4 color = type_color(notification->type);
        ImVec4 background = style.Colors[ImGuiCol_PopupBg];
        ImVec4 border = color;
        ImVec4 message_color = style.Colors[ImGuiCol_Text];
        ImVec4 detail_ink = detail_color();
        background.w = 0.95f * alpha;
        border.w = 0.80f * alpha;
        color.w = alpha;
        message_color.w *= alpha;
        detail_ink.w *= alpha;

        float icon_y = box_min.y + ((height - font_size) * 0.5f);
        float text_x = box_min.x + k_notification_padding.x + icon_width + k_notification_icon_spacing;
        float text_y = box_min.y + k_notification_padding.y;

        draw_list->AddRectFilled(box_min, box_max, ImGui::ColorConvertFloat4ToU32(background), k_notification_rounding);
        draw_list->AddRect(box_min, box_max, ImGui::ColorConvertFloat4ToU32(border), k_notification_rounding);
        draw_list->AddText(font, font_size, ImVec2(box_min.x + k_notification_padding.x, icon_y),
            ImGui::ColorConvertFloat4ToU32(color), notification->icon);
        draw_list->AddText(font, font_size, ImVec2(text_x, text_y), ImGui::ColorConvertFloat4ToU32(message_color),
            notification->message, NULL, text_width);

        if (has_detail)
        {
            draw_list->AddText(font, detail_size, ImVec2(text_x, text_y + message_size.y + k_notification_detail_spacing),
                ImGui::ColorConvertFloat4ToU32(detail_ink), notification->detail, NULL, text_width);
        }
    }

    draw_list->PopClipRect();
    ImGui::PopFont();
}
