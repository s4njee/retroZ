#pragma once

#include "audio/RateControl.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

struct SDL_AudioStream;

namespace retroz::audio {

// The default output device's sample rate, or 0 if SDL can't say (no audio).
int defaultDeviceSampleRate();

// Plays the core's 16-bit stereo audio on the default output device.
// SDL resamples from the core's rate to the device's; RateControl keeps latency steady.
class AudioOutput {
public:
    AudioOutput() = default;
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    // Opens (or reopens) the device for a core producing `sampleRate` Hz.
    bool open(double sampleRate, int latencyMs, bool measurePlayback = false);
    void close();
    void deviceRemoved(std::uint32_t id);
    bool isOpen() const;
    // Open, past the prefill and not paused.
    bool playing() const { return stream_ != nullptr && started_ && !paused_; }
    int latencyMs() const { return latencyMs_; }

    void push(const std::int16_t* interleavedStereo, std::size_t frames);

    // Call once per emulated frame: starts playback after the initial prefill and applies
    // dynamic rate control.
    void update();

    // Stops the device without discarding queued audio (used while paused or minimized).
    void pause();
    void resume();

    double queuedSeconds() const;
    double targetSeconds() const { return latencyMs_ / 1000.0; }
    double currentRatio() const { return ratio_; }
    // Cumulative requests the SDL playback stream could not entirely satisfy.
    std::uint64_t playbackShortfalls() const {
        return playbackShortfalls_.load(std::memory_order_relaxed);
    }

private:
    bool startPlayback();

    SDL_AudioStream* stream_ = nullptr;
    int inputRate_ = 0;
    int latencyMs_ = 64;
    bool started_ = false;
    bool paused_ = false;
    double ratio_ = 1.0;
    RateControl rateControl_;
    std::atomic<std::uint64_t> playbackShortfalls_{0};
};

} // namespace retroz::audio
