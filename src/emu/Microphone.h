// The microphone interface cores get through GET_MICROPHONE_INTERFACE. It keeps the core's
// handles; the sound itself comes from a MicrophoneInput the application makes
// (audio/MicrophoneCapture). Cores may call it from any of their threads.
#pragma once

#include <libretro.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace retroz::emu {

class MicrophoneInput {
public:
    virtual ~MicrophoneInput() = default;
    // Starts or stops listening, without waiting for the device.
    virtual void setActive(bool active) = 0;
    // Takes up to `count` 16-bit mono samples. Returns how many, or -1 if there is no microphone.
    // While the device starts, gives silence.
    virtual int read(std::int16_t* samples, std::size_t count) = 0;
};

// Makes an input giving `rate` samples a second. It doesn't listen until told to.
using MicrophoneFactory = std::function<std::unique_ptr<MicrophoneInput>(unsigned rate)>;

// Fills in the core's interface. Returns false without a factory: no microphone support.
bool provideMicrophone(retro_microphone_interface& out, MicrophoneFactory factory);
// Stops every microphone while the game doesn't run (the GUI is open); the core still sees its
// own as on.
void pauseMicrophones(bool paused);
// Closes what the core left open, once it is gone.
void closeMicrophones();

} // namespace retroz::emu
