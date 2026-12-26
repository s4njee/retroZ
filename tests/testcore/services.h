/* What the test core saw of the frontend's services, read by the tests through
 * retro_get_memory_data(TESTCORE_SERVICES). Switched on with the option testcore_services. */
#ifndef RETROZ_TESTCORE_SERVICES_H
#define RETROZ_TESTCORE_SERVICES_H

#include <stdint.h>

#define TESTCORE_SERVICES 0x103
#define TESTCORE_FRAME_USEC 16667
/* The callback mode (testcore_audio) gives this many frames of sound per call. */
#define TESTCORE_AUDIO_CHUNK 100
#define TESTCORE_MIC_RATE 16000
#define TESTCORE_MIC_SAMPLES 200

struct testcore_services {
    /* SET_FRAME_TIME_CALLBACK */
    int64_t frame_usec;
    uint32_t frame_time_calls;
    /* SET_AUDIO_BUFFER_STATUS_CALLBACK */
    uint32_t status_calls;
    uint32_t audio_active;
    uint32_t occupancy;
    uint32_t underrun;
    /* SET_AUDIO_CALLBACK */
    uint32_t audio_calls;
    uint32_t audio_state;
    uint32_t audio_state_calls;
    /* GET_THROTTLE_STATE and GET_FASTFORWARDING in the last retro_run */
    uint32_t throttle_mode;
    float throttle_rate;
    uint32_t fast_forwarding;
    /* GET_SAVESTATE_CONTEXT in the last retro_serialize / retro_unserialize, and the throttle
     * mode in the latter */
    uint32_t save_context;
    uint32_t load_context;
    uint32_t load_throttle_mode;
    /* SET_KEYBOARD_CALLBACK */
    uint32_t key_events;
    uint32_t keys_down;
    uint32_t last_key;
    uint32_t last_character;
    uint32_t last_modifiers;
    /* GET_USERNAME and GET_LED_INTERFACE: 1 answered, 2 answered with a name / a function */
    uint32_t username;
    uint32_t led;
    /* GET_GAME_INFO_EXT during retro_load_game and, for ext_outside, in retro_run */
    uint32_t ext_count;
    uint32_t ext_outside;
    uint32_t ext_in_archive;
    uint32_t ext_persistent;
    uint32_t ext_size;
    char ext_full_path[512];
    char ext_archive_path[512];
    char ext_archive_file[128];
    char ext_dir[512];
    char ext_name[128];
    char ext_ext[16];
    /* GET_VFS_INTERFACE: the version given, and whether the game was read through it */
    uint32_t vfs_version;
    uint32_t vfs_read;
    /* GET_MICROPHONE_INTERFACE, with testcore_microphone enabled. System RAM byte 202 turns the
     * microphone on; each retro_run then asks for TESTCORE_MIC_SAMPLES. */
    uint32_t mic_version;
    uint32_t mic_open;
    uint32_t mic_rate;
    uint32_t mic_state;
    int32_t mic_read; /* what read_mic returned */
    int32_t mic_first;
};

#endif
