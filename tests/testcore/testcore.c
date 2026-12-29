/*
 * retroZ test core: a tiny, deterministic libretro core used by the test suite.
 *
 * Content: any file with the .rztest extension (at least 1 byte); its bytes seed the output.
 *
 * Video (row 0 is a fixed palette so format conversion can be checked exactly):
 *   (0,0) red  (1,0) green  (2,0) blue  (3,0) white  (4,0) black
 *   every other pixel: a gradient that moves with the frame counter.
 *   Every 8th frame is a dupe (video_cb(NULL, ...)).
 *   Rows are padded by 64 bytes, so the pitch never equals width * bytes-per-pixel.
 *
 * Audio: square wave, 534 stereo frames per video frame at 32040 Hz.
 * Save RAM (2 KiB): [0..3] total frames run across sessions (u32 LE, continues from the
 *   restored save), [4..5] joypad mask from the last frame.
 *
 * Subsystem "pair": a .rztest game and an optional .rzadd add-on. System RAM byte 200 is the
 *   number of files given and byte 201 the add-on's first byte. The add-on has 16 bytes of save
 *   memory of its own, whose first byte counts frames.
 *
 * Core options:
 *   testcore_pixel_format  xrgb8888 | rgb565 | 0rgb1555
 *   testcore_resolution    256x224 | 512x448   (changes take effect via SET_GEOMETRY)
 *   testcore_rotation      0 | 90 | 180 | 270  (degrees counter-clockwise, SET_ROTATION)
 *   testcore_services      disabled | enabled  (registers every callback and reports what the
 *                          frontend did in struct testcore_services, services.h)
 *   testcore_audio         push | callback     (callback: sound only from SET_AUDIO_CALLBACK)
 *   testcore_latency       0 | 128 | 1000      (SET_MINIMUM_AUDIO_LATENCY, from retro_run)
 *   testcore_fullpath      disabled | enabled  (SET_CONTENT_INFO_OVERRIDE asks for .rztest games
 *                          by path; the core reads them through GET_VFS_INTERFACE)
 *   testcore_microphone    disabled | enabled  (opens a microphone, see services.h; it never
 *                          closes it, so that the frontend has to)
 */
#include "services.h"

#include <libretro.h>

#include <stdint.h>
#include <string.h>
#ifdef RETROZ_TEST_CRASH
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define MAX_WIDTH 512
#define MAX_HEIGHT 448
#define PITCH_PADDING 64
#define SAMPLE_RATE 32040.0
#define AUDIO_FRAMES 534
#define SRAM_SIZE 2048

static retro_environment_t environ_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_t audio_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;
static retro_log_printf_t log_cb;

static uint8_t framebuffer[(MAX_WIDTH * 4 + PITCH_PADDING) * MAX_HEIGHT];
static int16_t audio_buffer[AUDIO_FRAMES * 2];
static uint8_t sram[SRAM_SIZE];

static bool netplay_pixels;
static uint32_t pad_history;
static enum retro_pixel_format pixel_format = RETRO_PIXEL_FORMAT_XRGB8888;
static unsigned width = 256;
static unsigned height = 224;
#ifndef TESTCORE_NAME
#define TESTCORE_NAME "retroZ Test Core"
#endif
static uint32_t frame_counter;
/* System RAM for cheat tests: byte 0 counts frames, byte 1 counts cheat codes the frontend
 * set, bytes 16.. hold the last code. Byte 8 is left for RAM cheats to write. */
static uint8_t system_ram[256];
static uint32_t seed;
#define SUBSYSTEM_PAIR 0x100
#define MEMORY_MAIN 0x101
#define MEMORY_ADDON 0x102
static uint8_t addon_sram[16];
static bool addon;
static uint32_t audio_phase;
static bool initialized;
static struct testcore_services services;
static bool services_on;
static bool audio_on_demand;
static bool pointer_pressed;
static int16_t pointer_x, pointer_y;
static struct retro_vfs_interface* vfs;
static uint8_t file_data[4096];
static struct retro_microphone_interface mic_interface;
static retro_microphone_t* mic;

static const char* get_option(const char* key) {
    struct retro_variable var = {key, NULL};
    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value) return var.value;
    return NULL;
}

static void read_resolution(void) {
    const char* res = get_option("testcore_resolution");
    if (res && strcmp(res, "512x448") == 0) {
        width = 512;
        height = 448;
    } else {
        width = 256;
        height = 224;
    }
}

static void read_rotation(void) {
    const char* degrees = get_option("testcore_rotation");
    unsigned turns = 0;
    if (degrees && strcmp(degrees, "90") == 0) turns = 1;
    if (degrees && strcmp(degrees, "180") == 0) turns = 2;
    if (degrees && strcmp(degrees, "270") == 0) turns = 3;
    environ_cb(RETRO_ENVIRONMENT_SET_ROTATION, &turns);
}

static bool option_is(const char* key, const char* value) {
    const char* now = get_option(key);
    return now && strcmp(now, value) == 0;
}

static void read_latency(void) {
    unsigned ms = 0;
    if (option_is("testcore_latency", "128")) ms = 128;
    if (option_is("testcore_latency", "1000")) ms = 1000;
    environ_cb(RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY, ms ? &ms : NULL);
}

static void make_audio(unsigned frames) {
    /* A square wave whose period depends on the seed. */
    unsigned i;
    for (i = 0; i < frames; ++i) {
        int16_t s = ((audio_phase / (40 + seed % 40)) & 1) ? 8000 : -8000;
        audio_buffer[i * 2] = s;
        audio_buffer[i * 2 + 1] = (int16_t)-s;
        ++audio_phase;
    }
    audio_batch_cb(audio_buffer, frames);
}

static void RETRO_CALLCONV on_frame_time(retro_usec_t usec) {
    services.frame_usec = usec;
    ++services.frame_time_calls;
}
static void RETRO_CALLCONV on_buffer_status(bool active, unsigned occupancy, bool underrun) {
    ++services.status_calls;
    services.audio_active = active;
    services.occupancy = occupancy;
    services.underrun = underrun;
}
static void RETRO_CALLCONV on_audio(void) {
    ++services.audio_calls;
    make_audio(TESTCORE_AUDIO_CHUNK);
}
static void RETRO_CALLCONV on_audio_state(bool enabled) {
    services.audio_state = enabled;
    ++services.audio_state_calls;
}
static void RETRO_CALLCONV on_key(bool down, unsigned keycode, uint32_t character,
                                  uint16_t modifiers) {
    ++services.key_events;
    if (down) {
        ++services.keys_down;
    } else {
        --services.keys_down;
    }
    services.last_key = keycode;
    services.last_character = character;
    services.last_modifiers = modifiers;
}

static void copy_text(char* out, size_t size, const char* text) {
    out[0] = 0;
    if (text) strncat(out, text, size - 1);
}

static void start_services(void) {
    struct retro_frame_time_callback frame_time = {on_frame_time, TESTCORE_FRAME_USEC};
    struct retro_audio_buffer_status_callback status = {on_buffer_status};
    struct retro_keyboard_callback keyboard = {on_key};
    struct retro_led_interface led = {NULL};
    const struct retro_game_info_ext* ext = NULL;
    const char* name = "unset";

    environ_cb(RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK, &frame_time);
    environ_cb(RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK, &status);
    environ_cb(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &keyboard);
    if (environ_cb(RETRO_ENVIRONMENT_GET_USERNAME, &name)) services.username = name ? 2 : 1;
    if (environ_cb(RETRO_ENVIRONMENT_GET_LED_INTERFACE, &led)) {
        services.led = led.set_led_state ? 2 : 1;
        if (led.set_led_state) led.set_led_state(0, 1);
    }
    if (environ_cb(RETRO_ENVIRONMENT_GET_GAME_INFO_EXT, &ext) && ext) {
        services.ext_count = 1;
        services.ext_in_archive = ext->file_in_archive;
        services.ext_persistent = ext->persistent_data;
        services.ext_size = (uint32_t)ext->size;
        copy_text(services.ext_full_path, sizeof(services.ext_full_path), ext->full_path);
        copy_text(services.ext_archive_path, sizeof(services.ext_archive_path), ext->archive_path);
        copy_text(services.ext_archive_file, sizeof(services.ext_archive_file), ext->archive_file);
        copy_text(services.ext_dir, sizeof(services.ext_dir), ext->dir);
        copy_text(services.ext_name, sizeof(services.ext_name), ext->name);
        copy_text(services.ext_ext, sizeof(services.ext_ext), ext->ext);
    }
}

static void run_services(void) {
    struct retro_throttle_state throttle = {99, -1.0f};
    const struct retro_game_info_ext* ext = NULL;
    bool fast = false;
    environ_cb(RETRO_ENVIRONMENT_GET_THROTTLE_STATE, &throttle);
    environ_cb(RETRO_ENVIRONMENT_GET_FASTFORWARDING, &fast);
    services.throttle_mode = throttle.mode;
    services.throttle_rate = throttle.rate;
    services.fast_forwarding = fast;
    services.ext_outside = environ_cb(RETRO_ENVIRONMENT_GET_GAME_INFO_EXT, &ext);
}

static void start_microphone(void) {
    retro_microphone_params_t params = {TESTCORE_MIC_RATE};
    memset(&mic_interface, 0, sizeof(mic_interface));
    mic_interface.interface_version = RETRO_MICROPHONE_INTERFACE_VERSION;
    mic = NULL;
    if (!option_is("testcore_microphone", "enabled")) return;
    if (!environ_cb(RETRO_ENVIRONMENT_GET_MICROPHONE_INTERFACE, &mic_interface)) return;
    services.mic_version = mic_interface.interface_version;
    mic = mic_interface.open_mic(&params);
    services.mic_open = mic != NULL;
    params.rate = 0;
    if (mic && mic_interface.get_params(mic, &params)) services.mic_rate = params.rate;
}

static void run_microphone(void) {
    int16_t samples[TESTCORE_MIC_SAMPLES] = {0};
    const bool on = system_ram[202] != 0;
    if (!mic) return;
    if (mic_interface.get_mic_state(mic) != on) mic_interface.set_mic_state(mic, on);
    services.mic_state = mic_interface.get_mic_state(mic);
    services.mic_read = mic_interface.read_mic(mic, samples, TESTCORE_MIC_SAMPLES);
    services.mic_first = samples[0];
}

static uint32_t savestate_context(void) {
    enum retro_savestate_context context = RETRO_SAVESTATE_CONTEXT_UNKNOWN;
    environ_cb(RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT, &context);
    return (uint32_t)context;
}

/* Reads a game given by path. Returns its size, 0 if it can't. */
static size_t read_through_vfs(const char* path) {
    struct retro_vfs_file_handle* file;
    int64_t size;
    if (!vfs || !path) return 0;
    file = vfs->open(path, RETRO_VFS_FILE_ACCESS_READ, RETRO_VFS_FILE_ACCESS_HINT_NONE);
    if (!file) return 0;
    size = vfs->size(file);
    if (size > (int64_t)sizeof(file_data)) size = (int64_t)sizeof(file_data);
    size = vfs->read(file, file_data, (uint64_t)size);
    vfs->close(file);
    return size > 0 ? (size_t)size : 0;
}

static void write_pixel(uint8_t* row, unsigned x, uint8_t r, uint8_t g, uint8_t b) {
    switch (pixel_format) {
    case RETRO_PIXEL_FORMAT_XRGB8888: {
        uint32_t p = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        memcpy(row + x * 4, &p, 4);
        break;
    }
    case RETRO_PIXEL_FORMAT_RGB565: {
        uint16_t p = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        memcpy(row + x * 2, &p, 2);
        break;
    }
    default: {
        uint16_t p = (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
        memcpy(row + x * 2, &p, 2);
        break;
    }
    }
}

RETRO_API void retro_set_environment(retro_environment_t cb) {
    static const struct retro_variable vars[] = {
        {"testcore_pixel_format", "Pixel format; xrgb8888|rgb565|0rgb1555"},
        {"testcore_resolution", "Resolution; 256x224|512x448"},
        {"testcore_rotation", "Rotation; 0|90|180|270"},
        {"testcore_services", "Services; disabled|enabled"},
        {"testcore_audio", "Audio; push|callback"},
        {"testcore_latency", "Latency; 0|128|1000"},
        {"testcore_fullpath", "Games by path; disabled|enabled"},
        {"testcore_microphone", "Microphone; disabled|enabled"},
        {"testcore_netplay_pixels", "Netplay test pixels; disabled|enabled"},
        {NULL, NULL},
    };
    static const struct retro_system_content_info_override by_path[] = {
        {"rztest", true, false},
        {NULL, false, false},
    };
    struct retro_vfs_interface_info vfs_info = {3, NULL};
    static const struct retro_subsystem_memory_info main_memory[] = {{"srm", MEMORY_MAIN}};
    static const struct retro_subsystem_memory_info addon_memory[] = {{"sav", MEMORY_ADDON}};
    static const struct retro_subsystem_rom_info pair_roms[] = {
        {"Game", "rztest", false, false, true, main_memory, 1},
        {"Add-on", "rzadd", false, false, false, addon_memory, 1},
    };
    static const struct retro_subsystem_info subsystems[] = {
        {"Game with add-on", "pair", pair_roms, 2, SUBSYSTEM_PAIR},
        {NULL, NULL, NULL, 0, 0},
    };
    bool can_dupe = false;
    environ_cb = cb;
    cb(RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO, (void*)subsystems);
    cb(RETRO_ENVIRONMENT_SET_VARIABLES, (void*)vars);
    cb(RETRO_ENVIRONMENT_GET_CAN_DUPE, &can_dupe);
    memset(&services, 0, sizeof(services));
    vfs = NULL;
    if (option_is("testcore_fullpath", "enabled")) {
        cb(RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE, (void*)by_path);
        if (cb(RETRO_ENVIRONMENT_GET_VFS_INTERFACE, &vfs_info)) {
            vfs = vfs_info.iface;
            services.vfs_version = vfs_info.required_interface_version;
        }
    }
}

/* Mesen can only register the video callback after retro_init creates its renderer. */
RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) {
    video_cb = initialized ? cb : NULL;
}
RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) { audio_cb = cb; }
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { input_state_cb = cb; }

RETRO_API void retro_init(void) {
    struct retro_log_callback logger = {0};
    environ_cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logger);
    log_cb = logger.log;
    initialized = true;
    frame_counter = 0;
    pointer_pressed = false;
    audio_phase = 0;
    memset(sram, 0, sizeof(sram));
    memset(system_ram, 0, sizeof(system_ram));
    memset(addon_sram, 0, sizeof(addon_sram));
    addon = false;
}

RETRO_API void retro_deinit(void) { initialized = false; }

RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }

RETRO_API void retro_get_system_info(struct retro_system_info* info) {
    memset(info, 0, sizeof(*info));
    info->library_name = TESTCORE_NAME;
    info->library_version = "1.0";
    info->valid_extensions = "rztest|nes|gb|gbc|gba";
    info->need_fullpath = false;
    info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info* info) {
    memset(info, 0, sizeof(*info));
    info->geometry.base_width = width;
    info->geometry.base_height = height;
    info->geometry.max_width = MAX_WIDTH;
    info->geometry.max_height = MAX_HEIGHT;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps = 60.0;
    info->timing.sample_rate = SAMPLE_RATE;
}

/* Port 0's device goes to SRAM bytes 6..7, so tests see what the frontend set. */
RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device) {
    if (port != 0) return;
    sram[6] = (uint8_t)(device & 0xFF);
    sram[7] = (uint8_t)((device >> 8) & 0xFF);
}

RETRO_API void retro_reset(void) { frame_counter = 0; }

RETRO_API void retro_run(void) {
#ifdef RETROZ_TEST_CRASH
    RaiseException(0xE0525A01u, EXCEPTION_NONCONTINUABLE, 0, NULL);
#endif
    bool updated = false;
    unsigned bpp;
    size_t pitch;
    unsigned x, y;
    int16_t mask;
    uint32_t saved_frames;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated) {
        unsigned old_w = width, old_h = height;
        read_rotation();
        read_resolution();
        read_latency();
        if (old_w != width || old_h != height) {
            struct retro_game_geometry geom = {width, height, MAX_WIDTH, MAX_HEIGHT, 4.0f / 3.0f};
            environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &geom);
        }
    }

    input_poll_cb();
    mask = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK);
    if (netplay_pixels) {
        const uint16_t other = (uint16_t)input_state_cb(1, RETRO_DEVICE_JOYPAD, 0,
                                                         RETRO_DEVICE_ID_JOYPAD_MASK);
        pad_history = pad_history * 31u + ((uint32_t)other << 16) + (uint16_t)mask;
    }

    if (log_cb) {
        const unsigned start = 1u << RETRO_DEVICE_ID_JOYPAD_START;
        const bool pressed = (mask & start) != 0;
        const bool was_pressed = (sram[4] & start) != 0;
        if (frame_counter == 0) log_cb(RETRO_LOG_DEBUG, "Test input ready\n");
        if (pressed != was_pressed) {
            log_cb(RETRO_LOG_DEBUG, pressed ? "Test Start pressed\n" : "Test Start released\n");
        }
        const bool touch =
            input_state_cb(0, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_PRESSED) != 0;
        if (touch) {
            const int16_t touch_x =
                input_state_cb(0, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_X);
            const int16_t touch_y =
                input_state_cb(0, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_Y);
            if (!pointer_pressed || touch_x != pointer_x || touch_y != pointer_y) {
                log_cb(RETRO_LOG_DEBUG, "Test pointer pressed %d %d\n", (int)touch_x, (int)touch_y);
            }
            pointer_x = touch_x;
            pointer_y = touch_y;
        } else if (pointer_pressed) {
            log_cb(RETRO_LOG_DEBUG, "Test pointer released\n");
        }
        pointer_pressed = touch;
    }

    ++frame_counter;
    ++system_ram[0];
    if (addon) ++addon_sram[0];
    /* The save RAM counter continues from whatever the frontend restored. */
    saved_frames = (uint32_t)sram[0] | ((uint32_t)sram[1] << 8) | ((uint32_t)sram[2] << 16) |
                   ((uint32_t)sram[3] << 24);
    ++saved_frames;
    sram[0] = (uint8_t)(saved_frames & 0xFF);
    sram[1] = (uint8_t)((saved_frames >> 8) & 0xFF);
    sram[2] = (uint8_t)((saved_frames >> 16) & 0xFF);
    sram[3] = (uint8_t)((saved_frames >> 24) & 0xFF);
    sram[4] = (uint8_t)(mask & 0xFF);
    sram[5] = (uint8_t)((mask >> 8) & 0xFF);

    if (services_on) run_services();
    run_microphone();
    if (!audio_on_demand) make_audio(AUDIO_FRAMES);

    if (!netplay_pixels && frame_counter % 8 == 0) {
        video_cb(NULL, width, height, 0); /* dupe */
        return;
    }

    bpp = pixel_format == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2;
    pitch = (size_t)width * bpp + PITCH_PADDING;
    for (y = 0; y < height; ++y) {
        uint8_t* row = framebuffer + y * pitch;
        for (x = 0; x < width; ++x) {
            write_pixel(row, x, (uint8_t)(x + frame_counter), (uint8_t)(y + seed),
                        (uint8_t)(x ^ y));
        }
    }
    write_pixel(framebuffer, 0, 255, 0, 0);
    write_pixel(framebuffer, 1, 0, 255, 0);
    write_pixel(framebuffer, 2, 0, 0, 255);
    write_pixel(framebuffer, 3, 255, 255, 255);
    write_pixel(framebuffer, 4, 0, 0, 0);
    if (netplay_pixels) {
        write_pixel(framebuffer, 5, (uint8_t)pad_history, (uint8_t)(pad_history >> 8),
                    (uint8_t)(pad_history >> 16));
        write_pixel(framebuffer, 6, (uint8_t)(pad_history >> 24), 0, 0);
    }
    video_cb(framebuffer, width, height, pitch);
}

RETRO_API size_t retro_serialize_size(void) { return netplay_pixels ? 12 : 8; }

RETRO_API bool retro_serialize(void* data, size_t size) {
    if (size < retro_serialize_size()) return false;
    if (services_on) services.save_context = savestate_context();
    memcpy(data, &frame_counter, 4);
    memcpy((uint8_t*)data + 4, &audio_phase, 4);
    if (netplay_pixels) memcpy((uint8_t*)data + 8, &pad_history, 4);
    return true;
}

RETRO_API bool retro_unserialize(const void* data, size_t size) {
    if (size < retro_serialize_size()) return false;
    if (services_on) {
        struct retro_throttle_state throttle = {99, -1.0f};
        services.load_context = savestate_context();
        environ_cb(RETRO_ENVIRONMENT_GET_THROTTLE_STATE, &throttle);
        services.load_throttle_mode = throttle.mode;
    }
    memcpy(&frame_counter, data, 4);
    memcpy(&audio_phase, (const uint8_t*)data + 4, 4);
    if (netplay_pixels) memcpy(&pad_history, (const uint8_t*)data + 8, 4);
    return true;
}

RETRO_API void retro_cheat_reset(void) { system_ram[1] = 0; }

RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char* code) {
    size_t i;
    (void)index;
    if (!enabled || !code) return;
    ++system_ram[1];
    for (i = 0; i < 64 && code[i]; ++i) system_ram[16 + i] = (uint8_t)code[i];
    system_ram[16 + i] = 0;
}

/* Three fake discs behind the disk control interface, for the DISC tests. */
static bool tray_open;
static unsigned disc_index;
static bool set_eject_state(bool ejected) {
    tray_open = ejected;
    return true;
}
static bool get_eject_state(void) { return tray_open; }
static unsigned get_image_index(void) { return disc_index; }
static bool set_image_index(unsigned index) {
    if (!tray_open || index >= 3) return false;
    disc_index = index;
    return true;
}
static unsigned get_num_images(void) { return 3; }
static bool get_image_label(unsigned index, char* label, size_t len) {
    static const char* labels[] = {"Disc One", "Disc Two", "Disc Three"};
    if (index >= 3 || len == 0) return false;
    strncpy(label, labels[index], len - 1);
    label[len - 1] = 0;
    return true;
}

RETRO_API bool retro_load_game(const struct retro_game_info* game) {
    struct retro_disk_control_ext_callback discs;
    static const struct retro_input_descriptor descriptors[] = {
        {0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, "Fire"},
        {1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, "Jump"},
        {0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y,
         "Camera Y"},
        {0, RETRO_DEVICE_MOUSE, 0, 0, "Ignored mouse axis"},
        {0, 0, 0, 0, NULL},
    };
    /* Port 1 can have a pad, a mouse or a device the frontend can't feed; port 2 a pad. */
    static const struct retro_controller_description port1[] = {
        {"Pad", RETRO_DEVICE_JOYPAD},
        {"Mouse", RETRO_DEVICE_MOUSE},
        {"Real thing", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_NONE, 0)},
    };
    static const struct retro_controller_description port2[] = {
        {"Pad", RETRO_DEVICE_JOYPAD},
    };
    static const struct retro_controller_info ports[] = {
        {port1, 3},
        {port2, 1},
        {NULL, 0},
    };
    struct retro_audio_callback on_demand = {on_audio, on_audio_state};
    const char* fmt;
    const uint8_t* data = game ? (const uint8_t*)game->data : NULL;
    size_t size = game ? game->size : 0;
    size_t i;
    if (game && !data && vfs) {
        size = read_through_vfs(game->path);
        data = file_data;
        services.vfs_read = size > 0;
    }
    if (!video_cb || !data || size == 0) return false;
    netplay_pixels = option_is("testcore_netplay_pixels", "enabled");
    pad_history = 0;
    services_on = option_is("testcore_services", "enabled");
    if (services_on) start_services();
    start_microphone();
    audio_on_demand = option_is("testcore_audio", "callback") &&
                      environ_cb(RETRO_ENVIRONMENT_SET_AUDIO_CALLBACK, &on_demand);
    environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, (void*)descriptors);
    environ_cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, (void*)ports);
    memset(&discs, 0, sizeof(discs));
    discs.set_eject_state = set_eject_state;
    discs.get_eject_state = get_eject_state;
    discs.get_image_index = get_image_index;
    discs.set_image_index = set_image_index;
    discs.get_num_images = get_num_images;
    discs.get_image_label = get_image_label;
    tray_open = false;
    disc_index = 0;
    if (!netplay_pixels) environ_cb(RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE, &discs);

    seed = 0;
    for (i = 0; i < size; ++i) seed = seed * 31u + data[i];

    fmt = get_option("testcore_pixel_format");
    if (fmt && strcmp(fmt, "rgb565") == 0) {
        pixel_format = RETRO_PIXEL_FORMAT_RGB565;
    } else if (fmt && strcmp(fmt, "0rgb1555") == 0) {
        pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
    } else {
        pixel_format = RETRO_PIXEL_FORMAT_XRGB8888;
    }
    if (pixel_format != RETRO_PIXEL_FORMAT_0RGB1555 &&
        !environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &pixel_format)) {
        return false;
    }
    read_rotation();
    read_resolution();
    return true;
}

RETRO_API bool retro_load_game_special(unsigned type, const struct retro_game_info* info,
                                       size_t num) {
    if (type != SUBSYSTEM_PAIR || !info || num != 2 || !retro_load_game(&info[0])) return false;
    addon = info[1].data && info[1].size > 0;
    system_ram[200] = (uint8_t)(addon ? 2 : 1);
    system_ram[201] = addon ? *(const uint8_t*)info[1].data : 0;
    return true;
}

RETRO_API void retro_unload_game(void) {}

RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }

RETRO_API void* retro_get_memory_data(unsigned id) {
    if (id == RETRO_MEMORY_SYSTEM_RAM) return system_ram;
    if (id == TESTCORE_SERVICES) return &services;
    if (id == MEMORY_ADDON) return addon ? addon_sram : NULL;
    return id == RETRO_MEMORY_SAVE_RAM || id == MEMORY_MAIN ? sram : NULL;
}

RETRO_API size_t retro_get_memory_size(unsigned id) {
    if (id == RETRO_MEMORY_SYSTEM_RAM) return sizeof(system_ram);
    if (id == TESTCORE_SERVICES) return sizeof(services);
    if (id == MEMORY_ADDON) return addon ? sizeof(addon_sram) : 0;
    return id == RETRO_MEMORY_SAVE_RAM || id == MEMORY_MAIN ? sizeof(sram) : 0;
}
