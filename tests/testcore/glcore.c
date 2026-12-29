/*
 * A hardware-rendering libretro core for retroZ's tests: it asks for an OpenGL 3.3 core
 * context by default, or a legacy OpenGL context for content containing "compat".
 * It uses a bottom-left origin and draws a 320x240 frame whose bottom half is red and
 * whose top half is green, with a blue square in the top right corner so that a mirrored
 * picture can be told from a turned one.
 *
 * The green is never set while drawing: it is the clear color left in the core's context by
 * context_reset or the end of the previous frame, as cores that cache GL state rely on. If the
 * frontend disturbed the core's context between frames, the top half would come out wrong.
 *
 * Its savestate size, like Dolphin's, is worked out with GL: it reports no savestates unless
 * its own context is current (told apart by that green clear color).
 */
#include <libretro.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WIDTH 320
#define HEIGHT 240
#define MARK 20
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_SCISSOR_TEST 0x0C11
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_CLEAR_VALUE 0x0C22

typedef void (*clear_color_fn)(float, float, float, float);
typedef void (*clear_fn)(unsigned);
typedef void (*cap_fn)(unsigned);
typedef void (*rect_fn)(int, int, int, int);
typedef void (*bind_fb_fn)(unsigned, unsigned);
typedef void (*get_floatv_fn)(unsigned, float *);

static retro_environment_t environ_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static struct retro_hw_render_callback hw;
static clear_color_fn gl_clear_color;
static clear_fn gl_clear;
static cap_fn gl_enable, gl_disable;
static rect_fn gl_viewport, gl_scissor;
static bind_fb_fn gl_bind_framebuffer;
static get_floatv_fn gl_get_floatv;
static unsigned frames, resets, destroys;
static uint8_t system_ram[16];

static void context_reset(void) {
    gl_clear_color = (clear_color_fn)hw.get_proc_address("glClearColor");
    gl_clear = (clear_fn)hw.get_proc_address("glClear");
    gl_enable = (cap_fn)hw.get_proc_address("glEnable");
    gl_disable = (cap_fn)hw.get_proc_address("glDisable");
    gl_viewport = (rect_fn)hw.get_proc_address("glViewport");
    gl_scissor = (rect_fn)hw.get_proc_address("glScissor");
    gl_bind_framebuffer = (bind_fb_fn)hw.get_proc_address("glBindFramebuffer");
    gl_get_floatv = (get_floatv_fn)hw.get_proc_address("glGetFloatv");
    gl_clear_color(0.0f, 1.0f, 0.0f, 1.0f);
    ++resets;
}

static void context_destroy(void) { ++destroys; }

RETRO_API void retro_set_environment(retro_environment_t cb) { environ_cb = cb; }
RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { (void)cb; }
RETRO_API void retro_init(void) { frames = resets = destroys = 0; }
RETRO_API void retro_deinit(void) {}
RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }

RETRO_API void retro_get_system_info(struct retro_system_info *info) {
    memset(info, 0, sizeof(*info));
#ifdef RETROZ_PREFERRED /* named as the core retroZ offers Vulkan for */
    info->library_name = "dolphin-emu";
#else
    info->library_name = "retroZ GL Test Core";
#endif
    info->library_version = "1";
    info->valid_extensions = "rzgl";
    info->need_fullpath = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info) {
    memset(info, 0, sizeof(*info));
    info->geometry.base_width = WIDTH;
    info->geometry.base_height = HEIGHT;
    info->geometry.max_width = WIDTH;
    info->geometry.max_height = HEIGHT;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps = 60.0;
    info->timing.sample_rate = 44100.0;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device) {
    (void)port;
    (void)device;
}

RETRO_API void retro_reset(void) {}

RETRO_API void retro_run(void) {
    static int16_t silence[2 * 735];
    input_poll_cb();
    ++frames;
    system_ram[0] = (uint8_t)frames;
    system_ram[1] = (uint8_t)resets;
    system_ram[2] = (uint8_t)destroys;
    gl_bind_framebuffer(GL_FRAMEBUFFER, (unsigned)hw.get_current_framebuffer());
    gl_viewport(0, 0, WIDTH, HEIGHT);
    gl_disable(GL_SCISSOR_TEST);
    /* The top half: the clear color this context kept from before... */
    gl_clear(GL_COLOR_BUFFER_BIT);
    /* ...then the bottom half (bottom-left origin) in red, leaving red and the scissor set. */
    gl_enable(GL_SCISSOR_TEST);
    gl_scissor(0, 0, WIDTH, HEIGHT / 2);
    gl_clear_color(1.0f, 0.0f, 0.0f, 1.0f);
    gl_clear(GL_COLOR_BUFFER_BIT);
    /* The blue square that shows which corner is the top right. */
    gl_scissor(WIDTH - MARK, HEIGHT - MARK, MARK, MARK);
    gl_clear_color(0.0f, 0.0f, 1.0f, 1.0f);
    gl_clear(GL_COLOR_BUFFER_BIT);
    gl_clear_color(0.0f, 1.0f, 0.0f, 1.0f); /* the color the next frame starts with */
    gl_bind_framebuffer(GL_FRAMEBUFFER, 0);
    audio_batch_cb(silence, 735);
    video_cb(RETRO_HW_FRAME_BUFFER_VALID, WIDTH, HEIGHT, 0);
}

RETRO_API size_t retro_serialize_size(void) {
    float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (!gl_get_floatv) return 0;
    gl_get_floatv(GL_COLOR_CLEAR_VALUE, clear);
    return clear[0] == 0.0f && clear[1] == 1.0f && clear[2] == 0.0f ? 4 : 0;
}
RETRO_API bool retro_serialize(void *data, size_t size) {
    if (size < 4) return false;
    memcpy(data, &frames, 4);
    return true;
}
RETRO_API bool retro_unserialize(const void *data, size_t size) {
    if (size < 4) return false;
    memcpy(&frames, data, 4);
    return true;
}
RETRO_API void retro_cheat_reset(void) {}
RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code) {
    (void)index;
    (void)enabled;
    (void)code;
}

RETRO_API bool retro_load_game(const struct retro_game_info *game) {
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    const bool compat = game && game->data && game->size == 6 && memcmp(game->data, "compat", 6) == 0;
    if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) return false;
    memset(&hw, 0, sizeof(hw));
    hw.context_type = compat ? RETRO_HW_CONTEXT_OPENGL : RETRO_HW_CONTEXT_OPENGL_CORE;
    if (!compat) hw.version_major = hw.version_minor = 3;
    hw.context_reset = context_reset;
    hw.context_destroy = context_destroy;
    hw.depth = true;
    hw.stencil = true;
    hw.bottom_left_origin = true;
#ifdef RETROZ_PREFERRED /* asks for what the frontend prefers, as Dolphin does */
    {
        /* retroZ adds its own option to those of the core */
        static const struct retro_variable options[] = {{"glcore_option", "Option; a|b"}, {0, 0}};
        unsigned preferred = RETRO_HW_CONTEXT_OPENGL_CORE;
        environ_cb(RETRO_ENVIRONMENT_SET_VARIABLES, (void *)options);
        environ_cb(RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER, &preferred);
        hw.context_type = (enum retro_hw_context_type)preferred;
    }
#endif
    return environ_cb(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw); /* no software fallback */
}

RETRO_API bool retro_load_game_special(unsigned type, const struct retro_game_info *info,
                                       size_t num) {
    (void)type;
    (void)info;
    (void)num;
    return false;
}
RETRO_API void retro_unload_game(void) {}
RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
RETRO_API void *retro_get_memory_data(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? system_ram : NULL;
}
RETRO_API size_t retro_get_memory_size(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? sizeof(system_ram) : 0;
}
