// The interface of retroz-video, a small library around FFmpeg that reads the library's videos. It
// is separate from retroZ and opened while it runs, so retroZ works without it and shows stills.
// tools/build-video-runtime.sh builds it.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Goes up when anything below changes.
#define RZV_ABI 1

#if defined(RZV_BUILD) && defined(_WIN32)
#define RZV_API __declspec(dllexport)
#elif defined(RZV_BUILD)
#define RZV_API __attribute__((visibility("default")))
#else
#define RZV_API
#endif

typedef struct RzvVideo RzvVideo;

enum { RZV_ERROR = -1, RZV_END = 0, RZV_PICTURE = 1, RZV_SOUND = 2 };

// What rzv_next() read. The pointers are valid until the next call with the same video.
typedef struct RzvData {
    double time; // seconds from the start of the video

    // A picture: 8-bit Y, U and V, the last two at half the width and height (rounded up).
    const uint8_t* plane[3];
    int32_t stride[3];
    int32_t width, height;
    double pixel_aspect; // the width of a pixel for a height of 1
    int32_t full_range;  // 0..255 instead of 16..235
    int32_t bt709;       // the colors of HD video instead of SD

    // Sound: left and right in turn.
    const float* samples;
    int32_t sample_count; // for each side
    int32_t sample_rate;
} RzvData;

RZV_API int32_t rzv_abi(void);
// Null if the file isn't a video it can play. The path is UTF-8.
RZV_API RzvVideo* rzv_open(const char* path);
RZV_API int32_t rzv_next(RzvVideo* video, RzvData* data);
// Whether sound is read. It isn't at first.
RZV_API void rzv_set_sound(RzvVideo* video, int32_t on);
// Goes back to the start. 0 if that failed.
RZV_API int32_t rzv_rewind(RzvVideo* video);
RZV_API void rzv_close(RzvVideo* video);
// FFmpeg's version and license.
RZV_API const char* rzv_about(void);

#ifdef __cplusplus
}
#endif
