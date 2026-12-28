/* Stands in for retroz-video (src/library/RetrozVideo.h) in the tests of Videos, so they need no
 * FFmpeg. Its "videos" are text files: "video PICTURES SOUND END", at 10 pictures a second of 4x2
 * pixels whose Y says which picture it is. With SOUND 1 each comes with 0.1 s of sound at 1000 Hz
 * whose samples say the same. END is what follows the last: "end" or "damage". */
#define RZV_BUILD
#include "library/RetrozVideo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct RzvVideo {
    int pictures, has_sound, damaged;
    int at, sound_given, sound;
    uint8_t plane[8];
    float samples[200];
};

int32_t rzv_abi(void) { return RZV_ABI; }
const char* rzv_about(void) { return "test"; }

RzvVideo* rzv_open(const char* path) {
    char end[16] = "";
    RzvVideo* v = (RzvVideo*)calloc(1, sizeof *v);
#ifdef _MSC_VER
    FILE* file = NULL;
    int fields = 0;
    if (v && fopen_s(&file, path, "rb") == 0) {
        fields = fscanf_s(file, "video %d %d %15s", &v->pictures, &v->has_sound, end,
                          (unsigned)sizeof end);
    }
#else
    FILE* file = fopen(path, "rb");
    int fields = v && file ? fscanf(file, "video %d %d %15s", &v->pictures, &v->has_sound, end) : 0;
#endif
    if (file) fclose(file);
    if (fields != 3) {
        free(v);
        return NULL;
    }
    v->damaged = strcmp(end, "damage") == 0;
    return v;
}

int32_t rzv_next(RzvVideo* v, RzvData* out) {
    int i;
    memset(out, 0, sizeof *out);
    if (v->at >= v->pictures) return v->damaged ? RZV_ERROR : RZV_END;
    out->time = v->at / 10.0;
    if (v->has_sound && v->sound && !v->sound_given) {
        for (i = 0; i < 200; ++i) v->samples[i] = (float)v->at;
        out->samples = v->samples;
        out->sample_count = 100;
        out->sample_rate = 1000;
        v->sound_given = 1;
        return RZV_SOUND;
    }
    memset(v->plane, v->at, sizeof v->plane);
    for (i = 0; i < 3; ++i) {
        out->plane[i] = v->plane;
        out->stride[i] = 4;
    }
    out->width = 4;
    out->height = 2;
    out->pixel_aspect = 1;
    ++v->at;
    v->sound_given = 0;
    return RZV_PICTURE;
}

void rzv_set_sound(RzvVideo* v, int32_t on) { v->sound = on; }
int32_t rzv_rewind(RzvVideo* v) {
    v->at = v->sound_given = 0;
    return 1;
}
void rzv_close(RzvVideo* v) { free(v); }
