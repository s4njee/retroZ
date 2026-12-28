/* retroz-video (RetrozVideo.h): MP4 files with H.264 pictures and AAC or MP3 sound, read by FFmpeg.
   Built by tools/build-video-runtime.sh, not with retroZ. */
#define RZV_BUILD
#include "RetrozVideo.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

#include <string.h>

/* Scraped videos are a few hundred lines high. Refuse what would take far more memory and time. */
#define MAX_PIXELS (1920 * 1200)

struct RzvVideo {
    AVFormatContext* file;
    AVCodecContext* picture;
    AVCodecContext* sound; /* null: none, or one that can't be read */
    AVPacket* packet;
    AVFrame* frame;
    float* samples;
    unsigned samples_size;
    int picture_stream, sound_stream;
    int play_sound;
    int sound_waiting; /* the last packet was sound that isn't fully read */
    int ending;        /* the file is read; the decoder has pictures left */
};

int32_t rzv_abi(void) { return RZV_ABI; }

const char* rzv_about(void) { return "FFmpeg " RZV_FFMPEG_VERSION ", LGPL version 2.1 or later"; }

static AVCodecContext* open_decoder(const AVStream* stream) {
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    AVCodecContext* context = codec ? avcodec_alloc_context3(codec) : NULL;
    if (!context) return NULL;
    context->thread_count = 1;
    context->max_pixels = MAX_PIXELS;
    if (avcodec_parameters_to_context(context, stream->codecpar) < 0 ||
        avcodec_open2(context, codec, NULL) < 0) {
        avcodec_free_context(&context);
    }
    return context;
}

RzvVideo* rzv_open(const char* path) {
    RzvVideo* v;
    av_log_set_level(AV_LOG_QUIET);
    v = av_mallocz(sizeof *v);
    if (!v) return NULL;
    if (avformat_open_input(&v->file, path, NULL, NULL) < 0 ||
        avformat_find_stream_info(v->file, NULL) < 0) {
        rzv_close(v);
        return NULL;
    }
    v->picture_stream = av_find_best_stream(v->file, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    v->sound_stream = av_find_best_stream(v->file, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (v->picture_stream >= 0) v->picture = open_decoder(v->file->streams[v->picture_stream]);
    if (v->sound_stream >= 0) v->sound = open_decoder(v->file->streams[v->sound_stream]);
    v->packet = av_packet_alloc();
    v->frame = av_frame_alloc();
    if (!v->picture || !v->packet || !v->frame) {
        rzv_close(v);
        return NULL;
    }
    return v;
}

void rzv_close(RzvVideo* v) {
    if (!v) return;
    avcodec_free_context(&v->picture);
    avcodec_free_context(&v->sound);
    avformat_close_input(&v->file);
    av_packet_free(&v->packet);
    av_frame_free(&v->frame);
    av_freep(&v->samples);
    av_free(v);
}

void rzv_set_sound(RzvVideo* v, int32_t on) { v->play_sound = on != 0; }

static double seconds(const RzvVideo* v, int stream) {
    int64_t time = v->frame->best_effort_timestamp;
    double from = v->file->start_time == AV_NOPTS_VALUE
                      ? 0.0
                      : (double)v->file->start_time / AV_TIME_BASE;
    if (time == AV_NOPTS_VALUE) return 0.0;
    return (double)time * av_q2d(v->file->streams[stream]->time_base) - from;
}

static int32_t give_picture(RzvVideo* v, RzvData* out) {
    const AVFrame* f = v->frame;
    AVRational aspect;
    int i;
    if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return RZV_ERROR;
    for (i = 0; i < 3; ++i) {
        out->plane[i] = f->data[i];
        out->stride[i] = f->linesize[i];
    }
    out->width = f->width;
    out->height = f->height;
    aspect = av_guess_sample_aspect_ratio(v->file, v->file->streams[v->picture_stream], v->frame);
    out->pixel_aspect = aspect.num > 0 && aspect.den > 0 ? av_q2d(aspect) : 1.0;
    out->full_range = f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P;
    /* A file that doesn't say follows the usual rule: HD sizes have HD colors. */
    out->bt709 = f->colorspace == AVCOL_SPC_BT709 ||
                 (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720);
    out->time = seconds(v, v->picture_stream);
    return RZV_PICTURE;
}

/* 0 if the sound is in a form that isn't expected from AAC or MP3. */
static int32_t give_sound(RzvVideo* v, RzvData* out) {
    const AVFrame* f = v->frame;
    int right = f->ch_layout.nb_channels > 1 ? 1 : 0;
    int i;
    if (f->nb_samples <= 0 || f->sample_rate <= 0 || f->ch_layout.nb_channels < 1) return 0;
    av_fast_malloc(&v->samples, &v->samples_size, (size_t)f->nb_samples * 2 * sizeof(float));
    if (!v->samples) return 0;
    if (f->format == AV_SAMPLE_FMT_FLTP) {
        const float* l = (const float*)f->extended_data[0];
        const float* r = (const float*)f->extended_data[right];
        for (i = 0; i < f->nb_samples; ++i) {
            v->samples[2 * i] = l[i];
            v->samples[2 * i + 1] = r[i];
        }
    } else if (f->format == AV_SAMPLE_FMT_S16P) {
        const int16_t* l = (const int16_t*)f->extended_data[0];
        const int16_t* r = (const int16_t*)f->extended_data[right];
        for (i = 0; i < f->nb_samples; ++i) {
            v->samples[2 * i] = (float)l[i] / 32768.0f;
            v->samples[2 * i + 1] = (float)r[i] / 32768.0f;
        }
    } else {
        return 0;
    }
    out->samples = v->samples;
    out->sample_count = f->nb_samples;
    out->sample_rate = f->sample_rate;
    out->time = seconds(v, v->sound_stream);
    return RZV_SOUND;
}

int32_t rzv_next(RzvVideo* v, RzvData* out) {
    memset(out, 0, sizeof *out);
    for (;;) {
        int result;
        if (v->sound_waiting) {
            if (avcodec_receive_frame(v->sound, v->frame) >= 0) {
                if (give_sound(v, out)) return RZV_SOUND;
                continue;
            }
            v->sound_waiting = 0;
        }
        result = avcodec_receive_frame(v->picture, v->frame);
        if (result >= 0) return give_picture(v, out);
        if (result == AVERROR_EOF) return RZV_END;
        if (result != AVERROR(EAGAIN) || v->ending) return RZV_ERROR;

        /* The decoders want more of the file. A damaged packet is skipped. */
        if (av_read_frame(v->file, v->packet) < 0) {
            v->ending = 1;
            avcodec_send_packet(v->picture, NULL);
            continue;
        }
        if (v->packet->stream_index == v->picture_stream) {
            avcodec_send_packet(v->picture, v->packet);
        } else if (v->packet->stream_index == v->sound_stream && v->sound && v->play_sound) {
            v->sound_waiting = avcodec_send_packet(v->sound, v->packet) >= 0;
        }
        av_packet_unref(v->packet);
    }
}

int32_t rzv_rewind(RzvVideo* v) {
    const int64_t start = v->file->streams[v->picture_stream]->start_time;
    if (av_seek_frame(v->file, v->picture_stream, start == AV_NOPTS_VALUE ? 0 : start,
                      AVSEEK_FLAG_BACKWARD) < 0) {
        return 0;
    }
    avcodec_flush_buffers(v->picture);
    if (v->sound) avcodec_flush_buffers(v->sound);
    v->ending = v->sound_waiting = 0;
    return 1;
}
