#include "audio/AudioOutput.h"

#include "util/Log.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>

#include <cmath>

namespace retroz::audio {
namespace {
constexpr int kBytesPerFrame = 2 * sizeof(std::int16_t);

bool playbackDevicesEmpty() {
    int count = 0;
    auto* devices = SDL_GetAudioPlaybackDevices(&count);
    const bool empty = devices && count == 0;
    SDL_free(devices);
    return empty;
}

void SDLCALL countPlaybackShortfall(void* userdata, SDL_AudioStream*, int additionalBytes, int) {
    // The stream pulls what is already queued. SDL estimates the extra input bytes needed
    // after accounting for conversion and resampling.
    if (additionalBytes > 0) {
        auto& shortfalls = *static_cast<std::atomic<std::uint64_t>*>(userdata);
        shortfalls.fetch_add(1, std::memory_order_relaxed);
    }
}
} // namespace

AudioOutput::~AudioOutput() { close(); }

int defaultDeviceSampleRate() {
    if (playbackDevicesEmpty()) return 0;
    SDL_AudioSpec spec{};
    int frames = 0;
    if (!SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &frames)) return 0;
    return spec.freq > 0 ? spec.freq : 0;
}

bool AudioOutput::open(double sampleRate, int latencyMs, bool measurePlayback) {
    close();
    if (sampleRate <= 0.0 || playbackDevicesEmpty()) return false;

    inputRate_ = static_cast<int>(std::lround(sampleRate));
    latencyMs_ = latencyMs;

    // Ask for a small device buffer; the stream's queue (latencyMs) does the smoothing.
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");

    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, inputRate_};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                        measurePlayback ? countPlaybackShortfall : nullptr,
                                        &playbackShortfalls_);
    if (!stream_) {
        log::warn("Could not open audio device: {}", SDL_GetError());
        return false;
    }
    log::info("Audio: {} Hz from core ({:.3f} Hz reported), {} ms target latency ({})", inputRate_,
              sampleRate, latencyMs_, SDL_GetCurrentAudioDriver());
    return true;
}

void AudioOutput::close() {
    if (stream_) SDL_DestroyAudioStream(stream_); // also closes the device
    stream_ = nullptr;
    started_ = false;
    paused_ = false;
    ratio_ = 1.0;
}

void AudioOutput::deviceRemoved(std::uint32_t id) {
    // SDL keeps a default stream bound to the old device when the last endpoint disappears.
    if (!stream_) return;
    const bool noPlayback = playbackDevicesEmpty();
    if (noPlayback) log::debug("No playback devices remain; closing the audio stream");
    if (noPlayback || SDL_GetAudioStreamDevice(stream_) == id) close();
}

bool AudioOutput::isOpen() const { return stream_ && SDL_GetAudioStreamDevice(stream_) != 0; }

bool AudioOutput::startPlayback() {
    if (SDL_ResumeAudioStreamDevice(stream_)) return true;
    log::warn("Could not start audio playback: {}", SDL_GetError());
    close();
    return false;
}

void AudioOutput::push(const std::int16_t* interleavedStereo, std::size_t frames) {
    if (!stream_ || frames == 0) return;
    SDL_PutAudioStreamData(stream_, interleavedStereo, static_cast<int>(frames) * kBytesPerFrame);
}

double AudioOutput::queuedSeconds() const {
    if (!stream_ || inputRate_ == 0) return 0.0;
    const int bytes = SDL_GetAudioStreamQueued(stream_);
    return bytes <= 0 ? 0.0 : static_cast<double>(bytes) / kBytesPerFrame / inputRate_;
}

void AudioOutput::update() {
    if (!stream_ || paused_) return;
    const double queued = queuedSeconds();
    const double target = targetSeconds();

    if (!started_) {
        // Prefill to the target before starting, so playback doesn't begin with an underrun.
        if (queued >= target) {
            started_ = startPlayback();
        }
        return;
    }

    if (queued > target * 4.0) {
        // Something stalled us (e.g. a window drag). Drop the backlog instead of carrying
        // the extra latency forever.
        log::debug("Audio queue at {:.0f} ms, clearing", queued * 1000.0);
        SDL_ClearAudioStream(stream_);
        return;
    }

    ratio_ = rateControl_.ratio(queued, target);
    SDL_SetAudioStreamFrequencyRatio(stream_, static_cast<float>(ratio_));
}

void AudioOutput::pause() {
    if (!stream_ || paused_) return;
    SDL_PauseAudioStreamDevice(stream_);
    paused_ = true;
}

void AudioOutput::resume() {
    if (!stream_ || !paused_) return;
    paused_ = false;
    if (started_) started_ = startPlayback();
}

} // namespace retroz::audio
