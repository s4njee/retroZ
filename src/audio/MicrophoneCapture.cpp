#include "audio/MicrophoneCapture.h"

#include "util/Log.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_thread.h>

#include <algorithm>
#include <array>
#include <utility>

namespace retroz::audio {
namespace {
constexpr std::size_t kBytesPerSample = sizeof(std::int16_t);
constexpr unsigned kMostBehindMs = 100; // before old sound is dropped
constexpr unsigned kKeptMs = 20;        // what is left then, for the next read
} // namespace

std::size_t staleSamples(std::size_t available, std::size_t wanted, unsigned rate) {
    const std::size_t most = wanted + std::size_t{rate} * kMostBehindMs / 1000;
    if (available <= most) return 0;
    return available - wanted - std::size_t{rate} * kKeptMs / 1000;
}

MicrophoneCapture::MicrophoneCapture(unsigned rate, std::chrono::milliseconds retry)
    : rate_(rate), retry_(retry) {}

MicrophoneCapture::~MicrophoneCapture() {
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
    }
    changed_.notify_one();
    if (thread_.joinable()) thread_.join();
}

void MicrophoneCapture::setActive(bool active) {
    {
        const std::lock_guard lock(mutex_);
        if (std::exchange(wanted_, active) == active) return;
        failed_ = false;
        if (active && !thread_.joinable()) {
            thread_ = std::thread([this] {
                work();
                SDL_CleanupTLS(); // SDL only does this by itself for threads it made
            });
        }
    }
    changed_.notify_one();
}

int MicrophoneCapture::read(std::int16_t* samples, std::size_t count) {
    const std::lock_guard lock(mutex_);
    if (!wanted_ || failed_) return -1;
    if (!stream_) {
        std::fill_n(samples, count, std::int16_t{0});
        return static_cast<int>(count);
    }
    const auto available =
        static_cast<std::size_t>(std::max(SDL_GetAudioStreamAvailable(stream_), 0)) /
        kBytesPerSample;
    for (std::size_t stale = staleSamples(available, count, rate_); stale > 0;) {
        std::array<std::int16_t, 1024> dropped;
        const auto part = std::min(stale, dropped.size());
        if (SDL_GetAudioStreamData(stream_, dropped.data(),
                                   static_cast<int>(part * kBytesPerSample)) <= 0) {
            break;
        }
        stale -= part;
    }
    const int bytes =
        SDL_GetAudioStreamData(stream_, samples, static_cast<int>(count * kBytesPerSample));
    return bytes < 0 ? -1 : bytes / static_cast<int>(kBytesPerSample);
}

SDL_AudioStream* MicrophoneCapture::openDevice() const {
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, static_cast<int>(rate_)};
    auto* stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr, nullptr);
    if (stream && !SDL_ResumeAudioStreamDevice(stream)) {
        SDL_DestroyAudioStream(stream);
        return nullptr;
    }
    return stream;
}

void MicrophoneCapture::work() {
    bool warned = false;
    std::unique_lock lock(mutex_);
    for (;;) {
        const bool want = wanted_ && !quit_;
        if (want && !stream_) {
            lock.unlock();
            auto* stream = openDevice();
            if (stream) {
                log::info("Microphone on: {} Hz for the core", rate_);
            } else if (!std::exchange(warned, true)) {
                log::warn("Could not open the microphone: {}", SDL_GetError());
            }
            lock.lock();
            stream_ = stream;
            failed_ = !stream;
            if (stream) warned = false;
        } else if (!want && stream_) {
            auto* stream = std::exchange(stream_, nullptr);
            lock.unlock();
            SDL_DestroyAudioStream(stream); // also closes the device
            log::info("Microphone off");
            lock.lock();
        }
        const auto toDo = [this] { return quit_ || wanted_ != (stream_ != nullptr); };
        if (quit_ && !stream_) return;
        if (wanted_ && failed_) {
            // Perhaps one gets plugged in.
            changed_.wait_for(lock, retry_, [this] { return quit_ || !wanted_ || !failed_; });
        } else {
            changed_.wait(lock, toDo);
        }
    }
}

} // namespace retroz::audio
