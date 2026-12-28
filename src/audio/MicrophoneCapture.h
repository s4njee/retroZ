#pragma once

#include "emu/Microphone.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

struct SDL_AudioStream;

namespace retroz::audio {

// How many of the `available` samples to drop before reading `wanted`, so that what is read is
// never much older than now: a pause, or a core that reads less than it could, leaves a backlog.
std::size_t staleSamples(std::size_t available, std::size_t wanted, unsigned rate);

// The default recording device. It is open only while active, so the system's "microphone in
// use" light tells the truth. Opening and closing can take a good part of a second (and the
// first time, macOS and others ask the player), so a thread does both.
class MicrophoneCapture final : public emu::MicrophoneInput {
public:
    // `retry` is how long after a failed try the device is tried again.
    explicit MicrophoneCapture(unsigned rate, std::chrono::milliseconds retry = kRetry);
    ~MicrophoneCapture() override; // waits until the device is closed
    MicrophoneCapture(const MicrophoneCapture&) = delete;
    MicrophoneCapture& operator=(const MicrophoneCapture&) = delete;

    void setActive(bool active) override;
    int read(std::int16_t* samples, std::size_t count) override;

private:
    static constexpr std::chrono::milliseconds kRetry{3000};
    void work();
    SDL_AudioStream* openDevice() const;

    const unsigned rate_;
    const std::chrono::milliseconds retry_;
    std::mutex mutex_; // for everything below but the thread
    std::condition_variable changed_;
    SDL_AudioStream* stream_ = nullptr;
    bool wanted_ = false;
    bool failed_ = false; // the last try to open it did; it is tried again after retry_
    bool quit_ = false;
    std::thread thread_; // started when first active
};

} // namespace retroz::audio
