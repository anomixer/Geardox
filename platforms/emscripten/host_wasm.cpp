/*
 * Geardox - minimal libretro host for Emscripten
 *
 * The libretro core (built with `make platform=emscripten` in
 * platforms/libretro) does all the emulation work. This file is the thin
 * frontend that RetroArch would otherwise provide: it answers the core's
 * environment questions, hands it a system directory, and exposes a small
 * C API that the page calls to load content, run frames, and move pixels and
 * audio samples out to JavaScript.
 *
 * Build: see build.sh in this folder.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string>
#include <vector>
#include <emscripten/emscripten.h>

#include "libretro.h"

#include "../src/geardox_core.h"
#include "../src/audio/audio.h"
#include "../src/audio/midi_synth.h"
#include "../src/audio/midi_out.h"
#include "../src/media/media_file.h"
#include "../src/media/media_zip.h"
#include "../src/media/game_database.h"
#include "../src/media/game_descriptor.h"
#include "../src/input/keyboard.h"
#include "../src/input/keyboard_keys.h"

/* Provided by platforms/libretro/libretro.cpp, the core is file-static there. */
extern "C" GeardoxCore* geardox_libretro_core(void);

/* ------------------------------------------------------------------ */
/* VFS                                                                 */
/*                                                                     */
/* The libretro core lists folders (MT-32 ROM scan, soundfonts, game    */
/* folders) through the VFS interface RetroArch hands it. Without one   */
/* those scans find nothing, so implement it over plain stdio, which    */
/* Emscripten maps onto the in-memory filesystem.                       */
/* ------------------------------------------------------------------ */

struct HostFile
{
    FILE* handle;
    std::string path;
};

struct HostDir
{
    DIR* dir;
    struct dirent* entry;
    std::string name;
};

static const char* vfs_get_path(retro_vfs_file_handle* stream)
{
    HostFile* file = (HostFile*)stream;
    return file ? file->path.c_str() : NULL;
}

static retro_vfs_file_handle* vfs_open(const char* path, unsigned mode, unsigned hints)
{
    (void)hints;

    const char* spec = "rb";

    if (mode & RETRO_VFS_FILE_ACCESS_WRITE)
    {
        if (mode & RETRO_VFS_FILE_ACCESS_UPDATE_EXISTING)
            spec = (mode & RETRO_VFS_FILE_ACCESS_READ) ? "r+b" : "r+b";
        else
            spec = (mode & RETRO_VFS_FILE_ACCESS_READ) ? "w+b" : "wb";
    }
    else if (mode & RETRO_VFS_FILE_ACCESS_READ)
        spec = "rb";

    FILE* handle = fopen(path, spec);

    if (!handle && (mode & RETRO_VFS_FILE_ACCESS_UPDATE_EXISTING))
        handle = fopen(path, "w+b");

    if (!handle)
        return NULL;

    HostFile* file = new HostFile();
    file->handle = handle;
    file->path = path;
    return (retro_vfs_file_handle*)file;
}

static int vfs_close(retro_vfs_file_handle* stream)
{
    HostFile* file = (HostFile*)stream;

    if (!file)
        return -1;

    int result = fclose(file->handle);
    delete file;
    return result;
}

static int64_t vfs_size(retro_vfs_file_handle* stream)
{
    HostFile* file = (HostFile*)stream;

    if (!file)
        return -1;

    long here = ftell(file->handle);
    fseek(file->handle, 0, SEEK_END);
    long end = ftell(file->handle);
    fseek(file->handle, here, SEEK_SET);
    return end;
}

static int64_t vfs_tell(retro_vfs_file_handle* stream)
{
    HostFile* file = (HostFile*)stream;
    return file ? (int64_t)ftell(file->handle) : -1;
}

static int64_t vfs_seek(retro_vfs_file_handle* stream, int64_t offset, int whence)
{
    HostFile* file = (HostFile*)stream;

    if (!file)
        return -1;

    if (fseek(file->handle, (long)offset, whence) != 0)
        return -1;

    return (int64_t)ftell(file->handle);
}

static int64_t vfs_read(retro_vfs_file_handle* stream, void* buffer, uint64_t length)
{
    HostFile* file = (HostFile*)stream;
    return file ? (int64_t)fread(buffer, 1, (size_t)length, file->handle) : -1;
}

static int64_t vfs_write(retro_vfs_file_handle* stream, const void* buffer, uint64_t length)
{
    HostFile* file = (HostFile*)stream;
    return file ? (int64_t)fwrite(buffer, 1, (size_t)length, file->handle) : -1;
}

static int vfs_flush(retro_vfs_file_handle* stream)
{
    HostFile* file = (HostFile*)stream;
    return file ? fflush(file->handle) : -1;
}

static int vfs_remove(const char* path)
{
    return remove(path);
}

static int vfs_rename(const char* old_path, const char* new_path)
{
    return rename(old_path, new_path);
}

static int64_t vfs_truncate(retro_vfs_file_handle* stream, int64_t length)
{
    HostFile* file = (HostFile*)stream;

    if (!file)
        return -1;

    fflush(file->handle);
    return truncate(file->path.c_str(), (off_t)length) == 0 ? 0 : -1;
}

static int vfs_stat(const char* path, int32_t* size)
{
    struct stat info;

    if (stat(path, &info) != 0)
        return 0;

    int flags = RETRO_VFS_STAT_IS_VALID;

    if (S_ISDIR(info.st_mode))
        flags |= RETRO_VFS_STAT_IS_DIRECTORY;

    if (size)
        *size = (int32_t)info.st_size;

    return flags;
}

static int vfs_mkdir(const char* dir)
{
    return mkdir(dir, 0755);
}

static retro_vfs_dir_handle* vfs_opendir(const char* dir, bool include_hidden)
{
    (void)include_hidden;

    DIR* handle = opendir(dir);

    if (!handle)
        return NULL;

    HostDir* result = new HostDir();
    result->dir = handle;
    result->entry = NULL;
    result->name = dir;
    return (retro_vfs_dir_handle*)result;
}

static bool vfs_readdir(retro_vfs_dir_handle* handle)
{
    HostDir* dir = (HostDir*)handle;

    if (!dir)
        return false;

    dir->entry = readdir(dir->dir);
    return dir->entry != NULL;
}

static const char* vfs_dirent_get_name(retro_vfs_dir_handle* handle)
{
    HostDir* dir = (HostDir*)handle;
    return (dir && dir->entry) ? dir->entry->d_name : NULL;
}

static bool vfs_dirent_is_dir(retro_vfs_dir_handle* handle)
{
    HostDir* dir = (HostDir*)handle;

    if (!dir || !dir->entry)
        return false;

    if (dir->entry->d_type == DT_DIR)
        return true;

    if (dir->entry->d_type == DT_UNKNOWN || dir->entry->d_type == DT_LNK)
    {
        char path[4096];
        struct stat info;

        snprintf(path, sizeof(path), "%s/%s", dir->name.c_str(), dir->entry->d_name);
        return (stat(path, &info) == 0) && S_ISDIR(info.st_mode);
    }

    return false;
}

static int vfs_closedir(retro_vfs_dir_handle* handle)
{
    HostDir* dir = (HostDir*)handle;

    if (!dir)
        return -1;

    int result = closedir(dir->dir);
    delete dir;
    return result;
}

static retro_vfs_interface g_vfs_interface =
{
    vfs_get_path,
    vfs_open,
    vfs_close,
    vfs_size,
    vfs_tell,
    vfs_seek,
    vfs_read,
    vfs_write,
    vfs_flush,
    vfs_remove,
    vfs_rename,
    vfs_truncate,
    vfs_stat,
    vfs_mkdir,
    vfs_opendir,
    vfs_readdir,
    vfs_dirent_get_name,
    vfs_dirent_is_dir,
    vfs_closedir,
    NULL,   /* stat_64 */
    NULL,   /* set_readonly */
    NULL,   /* get_mtime */
    NULL,   /* set_mtime */
    NULL,   /* copy_begin */
    NULL,   /* copy_step */
    NULL,   /* copy_close */
};

static retro_environment_t environ_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;
static retro_keyboard_event_t keyboard_cb;

static std::string g_system_dir = "/";
static std::string g_save_dir = "/save";

static const void* g_video_ptr = NULL;
static unsigned g_video_w = 0;
static unsigned g_video_h = 0;
static unsigned g_video_pitch = 0;

static std::vector<short> g_audio;
static bool g_loaded = false;
static bool g_keyboard = false;

/* The core's poll_input() re-queries RETRO_DEVICE_KEYBOARD every frame and
 * synthesises key-ups for keys the frontend reports as released. The page
 * drives keys through the keyboard_event() callback (gdox_key), so we must
 * mirror that state here or poll_input() cancels every held modifier on the
 * next frame (shift+letter became lowercase, Alt/Ctrl were dropped). */
static bool g_key_down[RETROK_LAST];

/* PC joystick state. RetroArch normally supplies this through the
 * RETRO_DEVICE_PC_JOYSTICK controller; the web host has to do it itself.
 * The page can drive it from a Web Gamepad or from held keys. */
#define GDOX_RETRO_DEVICE_PC_JOYSTICK RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0)
#define GDOX_RETRO_DEVICE_GAMEPAD_KEYS RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_KEYBOARD, 0)
static uint32_t g_pad_buttons;
static int16_t g_pad_x;
static int16_t g_pad_y;
static int16_t g_pad_throttle;

/* ------------------------------------------------------------------ */
/* core options                                                        */
/* ------------------------------------------------------------------ */

/* The core asks for every option through RETRO_ENVIRONMENT_GET_VARIABLE and keeps
 * its own default when the answer is "no". Anything set from the page lives here. */
struct HostOption
{
    std::string key;
    std::string value;
};

static std::vector<HostOption> g_options;
static bool g_options_changed = false;

static const char* find_option(const char* key)
{
    for (size_t i = 0; i < g_options.size(); i++)
        if (g_options[i].key == key)
            return g_options[i].value.c_str();

    return NULL;
}

/* ------------------------------------------------------------------ */
/* environment                                                         */
/* ------------------------------------------------------------------ */

static void host_log(enum retro_log_level level, const char* fmt, ...)
{
    char buffer[2048];
    va_list args;

    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    const char* tag = "log";
    if (level == RETRO_LOG_ERROR) tag = "error";
    else if (level == RETRO_LOG_WARN) tag = "warn";
    else if (level == RETRO_LOG_DEBUG) tag = "debug";

    EM_ASM({
        if (window.gdoxLog)
            window.gdoxLog(UTF8ToString($0), UTF8ToString($1));
    }, tag, buffer);
}

static bool environment(unsigned cmd, void* data)
{
    switch (cmd)
    {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        {
            const enum retro_pixel_format* fmt = (const enum retro_pixel_format*)data;
            return (*fmt == RETRO_PIXEL_FORMAT_XRGB8888) || (*fmt == RETRO_PIXEL_FORMAT_RGB565);
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            *(const char**)data = g_system_dir.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            *(const char**)data = g_save_dir.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        {
            struct retro_log_callback* cb = (struct retro_log_callback*)data;
            cb->log = host_log;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
        {
            const struct retro_keyboard_callback* cb = (const struct retro_keyboard_callback*)data;
            keyboard_cb = cb->callback;
            g_keyboard = true;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            *(bool*)data = true;
            return true;
        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        case RETRO_ENVIRONMENT_SET_VARIABLES:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
        case RETRO_ENVIRONMENT_SET_HW_RENDER:
        case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
        case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE:
        {
            struct retro_variable* var = (struct retro_variable*)data;

            if (!var || !var->key)
                return false;

            var->value = find_option(var->key);
            return var->value != NULL;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            *(bool*)data = g_options_changed;
            g_options_changed = false;
            return true;
        case RETRO_ENVIRONMENT_GET_LANGUAGE:
            *(unsigned*)data = RETRO_LANGUAGE_ENGLISH;
            return true;
        case RETRO_ENVIRONMENT_GET_VFS_INTERFACE:
        {
            struct retro_vfs_interface_info* info = (struct retro_vfs_interface_info*)data;

            if (!info || (info->required_interface_version > 3))
                return false;

            info->required_interface_version = 3;
            info->iface = &g_vfs_interface;
            return true;
        }
        default:
            return false;
    }
}

/* ------------------------------------------------------------------ */
/* core callbacks                                                      */
/* ------------------------------------------------------------------ */

static void cb_video(const void* data, unsigned width, unsigned height, size_t pitch)
{
    if (data)
    {
        g_video_ptr = data;
        g_video_w = width;
        g_video_h = height;
        g_video_pitch = (unsigned)pitch;
    }
}

static size_t cb_audio(const int16_t* data, size_t frames)
{
    g_audio.insert(g_audio.end(), data, data + (frames * 2));
    return frames;
}

/* The page accumulates relative movement and button state. Snapshot it once per
 * frame in input_poll() so every input_state() query in that frame agrees. */
static int g_mouse_dx = 0;
static int g_mouse_dy = 0;
static int g_mouse_frame_dx = 0;
static int g_mouse_frame_dy = 0;
static unsigned g_mouse_buttons = 0;

static void cb_input_poll(void)
{
    g_mouse_frame_dx = g_mouse_dx;
    g_mouse_frame_dy = g_mouse_dy;
    g_mouse_dx = 0;
    g_mouse_dy = 0;
}

static int16_t cb_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if ((port == 0) && (device == RETRO_DEVICE_KEYBOARD) && (index == 0))
        return (id < RETROK_LAST && g_key_down[id]) ? 1 : 0;

    if ((port == 0) && (device == RETRO_DEVICE_MOUSE) && (index == 0))
    {
        switch (id)
        {
            case RETRO_DEVICE_ID_MOUSE_X:
                return (int16_t)CLAMP(g_mouse_frame_dx, -32768, 32767);
            case RETRO_DEVICE_ID_MOUSE_Y:
                return (int16_t)CLAMP(g_mouse_frame_dy, -32768, 32767);
            case RETRO_DEVICE_ID_MOUSE_LEFT:
                return (g_mouse_buttons & 0x01) != 0;
            case RETRO_DEVICE_ID_MOUSE_RIGHT:
                return (g_mouse_buttons & 0x02) != 0;
            case RETRO_DEVICE_ID_MOUSE_MIDDLE:
                return (g_mouse_buttons & 0x04) != 0;
            default:
                return 0;
        }
    }

    if ((port == 0) && (device == RETRO_DEVICE_JOYPAD) && (index == 0))
    {
        switch (id)
        {
            case RETRO_DEVICE_ID_JOYPAD_MASK:
                return (int16_t)g_pad_buttons;
            case RETRO_DEVICE_ID_JOYPAD_UP:
            case RETRO_DEVICE_ID_JOYPAD_DOWN:
            case RETRO_DEVICE_ID_JOYPAD_LEFT:
            case RETRO_DEVICE_ID_JOYPAD_RIGHT:
            case RETRO_DEVICE_ID_JOYPAD_A:
            case RETRO_DEVICE_ID_JOYPAD_B:
            case RETRO_DEVICE_ID_JOYPAD_X:
            case RETRO_DEVICE_ID_JOYPAD_Y:
                return (g_pad_buttons & (1u << id)) != 0;
            default:
                return 0;
        }
    }

    if ((port == 0) && (device == RETRO_DEVICE_ANALOG))
    {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT)
        {
            if (id == RETRO_DEVICE_ID_ANALOG_X)
                return g_pad_x;
            if (id == RETRO_DEVICE_ID_ANALOG_Y)
                return g_pad_y;
        }
        if ((index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) && (id == RETRO_DEVICE_ID_ANALOG_Y))
            return g_pad_throttle;   // CH FlightStick Pro throttle
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* API for the page                                                    */
/* ------------------------------------------------------------------ */

extern "C"
{

/* Set (or clear, with a NULL value) a core option before gdox_load(). */
EMSCRIPTEN_KEEPALIVE void gdox_set_option(const char* key, const char* value)
{
    if (!key || !key[0])
        return;

    for (size_t i = 0; i < g_options.size(); i++)
    {
        if (g_options[i].key == key)
        {
            g_options[i].value = value ? value : "";
            g_options_changed = true;
            return;
        }
    }

    HostOption option;
    option.key = key;
    option.value = value ? value : "";
    g_options.push_back(option);
    g_options_changed = true;
}

/* Extract a downloaded ZIP into an Emscripten FS folder. The core already
 * links MediaZip (miniz), so the browser host does not need a separate JS
 * unzip library. Unsafe entry names are filtered by MediaZip::ExtractAll.
 * Returns the number of files written, or -1 on failure. */
EMSCRIPTEN_KEEPALIVE int gdox_unzip(const char* zip_path, const char* folder)
{
    if (!zip_path || !folder || !zip_path[0] || !folder[0])
        return -1;

    MediaZip zip;

    if (!zip.Open(zip_path))
        return -1;

    if (!zip.ExtractAll(folder))
    {
        zip.Close();
        return -1;
    }

    int count = (int)mz_zip_reader_get_num_files(zip.GetArchive()) - (int)zip.GetLeftOut();
    zip.Close();
    MediaFile::RemoveFile(zip_path);
    return count;
}

/* Return the built-in game-database descriptor for an id (empty string when
 * unknown). The page uses this to apply EMS/MIDI settings to games imported
 * from the MT-32 catalog, whose ZIPs don't match the CRC-based gamedb lookup. */
EMSCRIPTEN_KEEPALIVE const char* gdox_db_descriptor(const char* id)
{
    static char buffer[16384];

    if (!id || !id[0])
        return "";

    int entry = GameDatabase::FindEntry(id);

    if (entry < 0)
        return "";

    const char* text = GameDatabase::GetDescriptor(entry);

    if (!text)
        return "";

    snprintf(buffer, sizeof(buffer), "%s", text);
    return buffer;
}

/* Report the guest modifier state, to trace host key injection. */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_keys(void)
{
    static char buffer[256];
    GeardoxCore* core = geardox_libretro_core();

    if (!core || !core->GetKeyboard())
        return "no keyboard";

    Keyboard* kb = core->GetKeyboard();
    snprintf(buffer, sizeof(buffer), "lshift=%d rshift=%d alt=%d ctrl=%d eight=%d",
        kb->IsKeyPressed(GDOX_KEY_LEFT_SHIFT) ? 1 : 0,
        kb->IsKeyPressed(GDOX_KEY_RIGHT_SHIFT) ? 1 : 0,
        (kb->IsKeyPressed(GDOX_KEY_LEFT_ALT) || kb->IsKeyPressed(GDOX_KEY_RIGHT_ALT)) ? 1 : 0,
        (kb->IsKeyPressed(GDOX_KEY_LEFT_CTRL) || kb->IsKeyPressed(GDOX_KEY_RIGHT_CTRL)) ? 1 : 0,
        kb->IsKeyPressed(GDOX_KEY_8) ? 1 : 0);
    return buffer;
}

/* Parse a .gdox file and report the DOS memory settings the core will see.
 * Useful to confirm an EMS request actually reaches the DOS setup path. */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_descriptor(const char* path)
{
    static char buffer[256];

    if (!path || !path[0])
        return "no path";

    GameDescriptor descriptor;

    if (!descriptor.Load(path))
        return "parse failed";

    const GDOX_Game_Info& info = descriptor.GetInfo();
    snprintf(buffer, sizeof(buffer), "name=%s ems_kb=%d memory=%d",
        info.name.c_str(), info.ems_kb, (int)info.memory);
    return buffer;
}

EMSCRIPTEN_KEEPALIVE int gdox_init(void)
{
    retro_set_environment(environment);
    retro_set_video_refresh(cb_video);
    retro_set_audio_sample_batch(cb_audio);
    retro_set_audio_sample(NULL);
    retro_set_input_poll(cb_input_poll);
    retro_set_input_state(cb_input_state);

    retro_init();
    g_pad_buttons = 0;
    g_pad_x = g_pad_y = g_pad_throttle = 0;
    return 1;
}

EMSCRIPTEN_KEEPALIVE int gdox_load(const char* path)
{
    struct retro_game_info info;

    memset(g_key_down, 0, sizeof(g_key_down));
    memset(&info, 0, sizeof(info));
    info.path = path;

    if (!retro_load_game(&info))
    {
        g_loaded = false;
        return 0;
    }

    g_loaded = true;
    return 1;
}

EMSCRIPTEN_KEEPALIVE void gdox_unload(void)
{
    if (g_loaded)
    {
        retro_unload_game();
        g_loaded = false;
    }

    memset(g_key_down, 0, sizeof(g_key_down));
    g_pad_buttons = 0;
    g_pad_x = g_pad_y = g_pad_throttle = 0;
}

EMSCRIPTEN_KEEPALIVE void gdox_run(void)
{
    if (!g_loaded)
        return;

    g_audio.clear();
    retro_run();
}

EMSCRIPTEN_KEEPALIVE void gdox_reset(void)
{
    if (g_loaded)
        retro_reset();
}

EMSCRIPTEN_KEEPALIVE const void* gdox_video_ptr(void)
{
    return g_video_ptr;
}

EMSCRIPTEN_KEEPALIVE unsigned gdox_video_width(void)
{
    return g_video_w;
}

EMSCRIPTEN_KEEPALIVE unsigned gdox_video_height(void)
{
    return g_video_h;
}

EMSCRIPTEN_KEEPALIVE unsigned gdox_video_pitch(void)
{
    return g_video_pitch;
}

EMSCRIPTEN_KEEPALIVE const short* gdox_audio_ptr(void)
{
    return g_audio.empty() ? NULL : &g_audio[0];
}

EMSCRIPTEN_KEEPALIVE unsigned gdox_audio_frames(void)
{
    return (unsigned)(g_audio.size() / 2);
}

EMSCRIPTEN_KEEPALIVE void gdox_audio_clear(void)
{
    g_audio.clear();
}

/* Plug/unplug the PC joystick on controller port 0. The core only reads
 * joypad/analog input when that port is the PC Joystick subclass; without
 * this call every game-port axis and button stays at zero. */
EMSCRIPTEN_KEEPALIVE void gdox_set_joystick(int enabled)
{
    retro_set_controller_port_device(0, enabled
        ? GDOX_RETRO_DEVICE_PC_JOYSTICK
        : GDOX_RETRO_DEVICE_GAMEPAD_KEYS);
}

/* Analog values are -32768..32767; buttons is a RetroPad bitmask
 * (B=button 1, A=button 2, Y=button 3, X=button 4, plus D-pad bits).
 * throttle is the flightstick's second-axis value. */
EMSCRIPTEN_KEEPALIVE void gdox_pad(int x, int y, unsigned buttons, int throttle)
{
    g_pad_x = (int16_t)CLAMP(x, -32768, 32767);
    g_pad_y = (int16_t)CLAMP(y, -32768, 32767);
    g_pad_buttons = buttons & 0xFFFFu;
    g_pad_throttle = (int16_t)CLAMP(throttle, -32768, 32767);
}

/* Relative mouse movement in CSS pixels; buttons is a bitmask (1 left, 2 right, 4 middle). */
EMSCRIPTEN_KEEPALIVE void gdox_mouse(int dx, int dy, unsigned buttons)
{
    g_mouse_dx += dx;
    g_mouse_dy += dy;
    g_mouse_buttons = buttons & 0x07;
}

EMSCRIPTEN_KEEPALIVE void gdox_key(int down, unsigned keycode, unsigned character)
{
    if (keycode < RETROK_LAST)
        g_key_down[keycode] = down ? true : false;

    if (g_keyboard && keyboard_cb)
        keyboard_cb(down ? 1 : 0, keycode, character, 0);
}

EMSCRIPTEN_KEEPALIVE double gdox_fps(void)
{
    struct retro_system_av_info av;

    memset(&av, 0, sizeof(av));
    retro_get_system_av_info(&av);
    return av.timing.fps > 1.0 ? av.timing.fps : 60.0;
}

EMSCRIPTEN_KEEPALIVE double gdox_sample_rate(void)
{
    struct retro_system_av_info av;

    memset(&av, 0, sizeof(av));
    retro_get_system_av_info(&av);
    return av.timing.sample_rate > 1000.0 ? av.timing.sample_rate : 48000.0;
}

EMSCRIPTEN_KEEPALIVE const char* gdox_core_name(void)
{
    struct retro_system_info info;

    memset(&info, 0, sizeof(info));
    retro_get_system_info(&info);
    return info.library_name ? info.library_name : "Geardox";
}

EMSCRIPTEN_KEEPALIVE const char* gdox_core_version(void)
{
    struct retro_system_info info;

    memset(&info, 0, sizeof(info));
    retro_get_system_info(&info);
    return info.library_version ? info.library_version : "";
}

/* Debug helper: list a folder through the same code path the core uses. */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_list(const char* path)
{
    static char buffer[1024];
    std::vector<std::string> folders;
    std::vector<std::string> files;

    bool ok = MediaFile::ListDirectory(path, folders, files);

    snprintf(buffer, sizeof(buffer), "%s dirs=%u files=%u:", ok ? "ok" : "FAIL",
        (unsigned)folders.size(), (unsigned)files.size());

    for (size_t i = 0; i < files.size(); i++)
    {
        strncat(buffer, " ", sizeof(buffer) - strlen(buffer) - 1);
        strncat(buffer, files[i].c_str(), sizeof(buffer) - strlen(buffer) - 1);
    }

    return buffer;
}

/* Debug helper: snapshot pending movement and report the exact values the core
 * reads through input_state(). */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_mouse(void)
{
    static char buffer[128];

    cb_input_poll();

    snprintf(buffer, sizeof(buffer), "dx=%d dy=%d left=%d right=%d middle=%d",
        cb_input_state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X),
        cb_input_state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_Y),
        cb_input_state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_LEFT),
        cb_input_state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_RIGHT),
        cb_input_state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_MIDDLE));

    return buffer;
}

/* Debug helper: report the values the core would read from the game port. */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_pad(void)
{
    static char buffer[160];

    snprintf(buffer, sizeof(buffer),
        "x=%d y=%d buttons=0x%X throttle=%d mask=0x%X",
        cb_input_state(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X),
        cb_input_state(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y),
        g_pad_buttons,
        cb_input_state(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y),
        cb_input_state(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK));

    return buffer;
}

/* Debug helper: report which MT-32 ROM sets the core recognises in a folder. */EMSCRIPTEN_KEEPALIVE const char* gdox_debug_mt32_scan(const char* folder)
{
    static char buffer[1024];
    MidiSynth::MidiSynth_MT32_ROMs sets[MIDI_SYNTH_MT32_SETS];
    int count = MidiSynth::ScanMT32ROMs(folder, sets, MIDI_SYNTH_MT32_SETS);

    buffer[0] = 0;

    for (int i = 0; (i < count) && (i < MIDI_SYNTH_MT32_SETS); i++)
    {
        if (i > 0)
            strncat(buffer, " | ", sizeof(buffer) - strlen(buffer) - 1);
        strncat(buffer, sets[i].name, sizeof(buffer) - strlen(buffer) - 1);
    }

    if (count == 0)
        snprintf(buffer, sizeof(buffer), "none");

    return buffer;
}

EMSCRIPTEN_KEEPALIVE const char* gdox_midi_status(void)
{
    static char buffer[512];
    GeardoxCore* core = geardox_libretro_core();

    if (!core || !core->GetAudio())
        return "no core";

    MidiSynth* synth = core->GetAudio()->GetMidiSynth();

    if (!synth)
        return "no synth";

    MidiSynth::MidiSynth_Status status;

    memset(&status, 0, sizeof(status));
    synth->GetStatus(&status);

    snprintf(buffer, sizeof(buffer), "engine=%d mt32=%d sf=%d name=%s voices=%d/%d dropped=%u render=%.2fms",
        status.engine, status.mt32_open ? 1 : 0, status.soundfont_open ? 1 : 0,
        status.mt32_open ? status.mt32_name : "-", status.voices, status.max_voices, status.dropped,
        status.render_ms);

    return buffer;
}

/* Debug helper: drive the MPU-401 from the host side, bypassing the guest.
 * Tells apart "the emulated chip is not wired up" from "the guest never wrote to it". */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_mpu(void)
{
    static char buffer[512];
    GeardoxCore* core = geardox_libretro_core();

    if (!core || !core->GetAudio() || !core->GetScheduler())
        return "no core";

    const GDOX_Machine_Config& config = core->GetMachineConfig();
    Audio* audio = core->GetAudio();
    u64 clocks = core->GetScheduler()->GetClocks();

    u8 status = audio->Read(0x331, clocks);
    audio->Write(0x331, 0x3F, clocks);
    u8 ack = audio->Read(0x330, clocks);

    MidiOut* midi = audio->GetMidiOut();
    const MidiOut::MidiOut_Stats* stats = midi->GetStats();

    snprintf(buffer, sizeof(buffer),
        "mpu=%d card=%d status=%02X ack=%02X cap=%d act=%d played=%d det=%d msgs=%u bytes=%u drop=%u",
        (int)config.mpu, (int)config.sound_card, status, ack,
        (int)midi->GetCapture(), audio->GetMidiSynth()->IsActive() ? 1 : 0, midi->HasPlayed() ? 1 : 0,
        midi->GetDetected(), stats->messages, stats->bytes, stats->dropped);

    return buffer;
}

/* Debug helper: feed one note straight into MidiOut, so a silent synth can be told
 * apart from MIDI that never leaves the guest. */
EMSCRIPTEN_KEEPALIVE void gdox_debug_note(int note, int velocity)
{
    GeardoxCore* core = geardox_libretro_core();

    if (!core || !core->GetAudio())
        return;

    MidiOut* midi = core->GetAudio()->GetMidiOut();

    midi->Write(0x91, 1);   /* MT-32 parts are on channels 2-9 by default */
    midi->Write((u8)note, 1);
    midi->Write((u8)velocity, 1);
}

/* Debug helper: render the synth on its own, so the mixer can be ruled out. */
EMSCRIPTEN_KEEPALIVE const char* gdox_debug_synth(int frames)
{
    static char buffer[256];
    static short scratch[8192];
    GeardoxCore* core = geardox_libretro_core();

    if (!core || !core->GetAudio())
        return "no core";

    MidiSynth* synth = core->GetAudio()->GetMidiSynth();

    if (!synth)
        return "no synth";

    frames = CLAMP(frames, 1, 4096);
    memset(scratch, 0, sizeof(short) * 2 * frames);
    synth->Render(scratch, frames);

    int peak = 0;

    for (int i = 0; i < frames * 2; i++)
    {
        int value = scratch[i] < 0 ? -scratch[i] : scratch[i];

        if (value > peak)
            peak = value;
    }

    MidiSynth::MidiSynth_Status status;

    memset(&status, 0, sizeof(status));
    synth->GetStatus(&status);

    snprintf(buffer, sizeof(buffer), "engine=%d voices=%d/%d peak=%d", status.engine, status.voices,
        status.max_voices, peak);

    return buffer;
}


}

/* Emscripten only marks the runtime as running once main() has been called.
 * There is nothing to do here: the page drives the core through the API above. */
int main(void)
{
    return 0;
}
