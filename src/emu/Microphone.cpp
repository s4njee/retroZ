#include "emu/Microphone.h"

#include "util/Log.h"

#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

struct retro_microphone {
    std::unique_ptr<retroz::emu::MicrophoneInput> input;
    unsigned rate = 0;
    bool active = false; // as the core set it
};

namespace retroz::emu {
namespace {

constexpr unsigned kDefaultRate = 44100;
constexpr unsigned kLowestRate = 4000, kHighestRate = 192000;

// The one core's microphones (its callbacks carry no pointer of ours).
struct Microphones {
    std::mutex mutex;
    MicrophoneFactory factory;
    std::vector<std::unique_ptr<retro_microphone>> open;
    bool paused = false;

    // Null for a handle that isn't open. Call with the mutex held.
    retro_microphone* find(const retro_microphone* handle) {
        const auto it = std::ranges::find(open, handle, &std::unique_ptr<retro_microphone>::get);
        return it == open.end() ? nullptr : it->get();
    }
};
Microphones gMicrophones;

retro_microphone* RETRO_CALLCONV openMic(const retro_microphone_params* params) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    if (!m.factory) return nullptr;
    auto mic = std::make_unique<retro_microphone>();
    mic->rate = params && params->rate != 0 ? std::clamp(params->rate, kLowestRate, kHighestRate)
                                            : kDefaultRate;
    mic->input = m.factory(mic->rate);
    if (!mic->input) return nullptr;
    log::debug("The core opened a microphone at {} Hz", mic->rate);
    return m.open.emplace_back(std::move(mic)).get();
}

void RETRO_CALLCONV closeMic(retro_microphone* handle) {
    std::unique_ptr<retro_microphone> closing; // outside the lock: it may wait for the device
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    const auto it = std::ranges::find(m.open, handle, &std::unique_ptr<retro_microphone>::get);
    if (it == m.open.end()) return;
    closing = std::move(*it);
    m.open.erase(it);
}

bool RETRO_CALLCONV getParams(const retro_microphone* handle, retro_microphone_params* params) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    const auto* mic = m.find(handle);
    if (!mic || !params) return false;
    params->rate = mic->rate;
    return true;
}

bool RETRO_CALLCONV setMicState(retro_microphone* handle, bool active) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    auto* mic = m.find(handle);
    if (!mic) return false;
    if (std::exchange(mic->active, active) != active && !m.paused) mic->input->setActive(active);
    return true;
}

bool RETRO_CALLCONV getMicState(const retro_microphone* handle) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    const auto* mic = m.find(handle);
    return mic && mic->active;
}

int RETRO_CALLCONV readMic(retro_microphone* handle, std::int16_t* samples, std::size_t count) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    auto* mic = m.find(handle);
    if (!mic || !samples || !mic->active || m.paused) return -1;
    return mic->input->read(samples, count);
}

} // namespace

bool provideMicrophone(retro_microphone_interface& out, MicrophoneFactory factory) {
    if (!factory) return false;
    {
        const std::lock_guard lock(gMicrophones.mutex);
        gMicrophones.factory = std::move(factory);
    }
    out = {RETRO_MICROPHONE_INTERFACE_VERSION,
           openMic,
           closeMic,
           getParams,
           setMicState,
           getMicState,
           readMic};
    return true;
}

void pauseMicrophones(bool paused) {
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    if (std::exchange(m.paused, paused) == paused) return;
    for (const auto& mic : m.open) {
        if (mic->active) mic->input->setActive(!paused);
    }
}

void closeMicrophones() {
    std::vector<std::unique_ptr<retro_microphone>> closing;
    auto& m = gMicrophones;
    const std::lock_guard lock(m.mutex);
    closing.swap(m.open);
    m.factory = nullptr;
    m.paused = false;
}

} // namespace retroz::emu
