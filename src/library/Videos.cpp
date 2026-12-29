#include "library/Videos.h"

#include "library/RetrozVideo.h"
#include "platform/Platform.h"
#include "util/Log.h"

#include <SDL3/SDL_loadso.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

constexpr std::size_t kAhead = 4; // pictures read before they are due
// Sound goes to the device this long before it is heard, about what the pictures are ahead.
constexpr double kSoundAhead = 0.15;
constexpr double kSoundSlip = 0.08; // further from its picture than this, it is put right
constexpr double kLate = 0.25;      // further behind than this, a video waits instead of rushing

struct Sound {
    double time = 0;
    int rate = 0;
    std::vector<float> samples;
};

double seconds(std::uint64_t ns) { return static_cast<double>(ns) / 1e9; }

} // namespace

struct Videos::Api {
    decltype(&rzv_open) open = nullptr;
    decltype(&rzv_next) next = nullptr;
    decltype(&rzv_set_sound) setSound = nullptr;
    decltype(&rzv_rewind) rewind = nullptr;
    decltype(&rzv_close) close = nullptr;
};

struct Videos::Player {
    explicit Player(fs::path path) : file(std::move(path)) {}
    const fs::path file;
    std::atomic<bool> stopping = false;
    std::atomic<bool> withSound = false;
    std::atomic<bool> finished = false; // the thread is about to end

    std::mutex mutex;
    std::condition_variable room;
    std::deque<VideoPicture> pictures; // read, and not due yet
    std::vector<VideoPicture> spare;   // their memory is used again
    std::deque<Sound> sounds;
    bool broken = false;

    // The main thread's
    VideoPicture shown;
    std::uint64_t revision = 0; // 0: nothing to show yet
    double start = 0;           // the clock's time at the video's 0
};

std::vector<fs::path> videoLibraries() {
    using platform::Os;
    constexpr auto os = platform::currentOs();
    const char* name = os == Os::Windows ? "retroz-video.dll"
                       : os == Os::MacOS ? "libretroz-video.dylib"
                                         : "libretroz-video.so";
    std::vector<fs::path> paths;
    if (const auto base = platform::executableDir(); !base.empty()) {
        paths.push_back(base / name);
        if constexpr (os == Os::MacOS) paths.push_back(base.parent_path() / "Frameworks" / name);
        if constexpr (os == Os::Linux)
            paths.push_back(base.parent_path() / "lib" / "retroz" / name);
    }
    if constexpr (os == Os::Linux) paths.emplace_back(name); // the system's folders
    return paths;
}

Videos::Videos(const std::vector<fs::path>& libraries, VideoSound* sound) : sound_(sound) {
    for (const auto& path : libraries) {
        const auto name = platform::pathToUtf8(path);
        SDL_SharedObject* library = SDL_LoadObject(name.c_str());
        if (!library) continue;
        auto api = std::make_shared<Api>();
        decltype(&rzv_abi) abi = nullptr;
        decltype(&rzv_about) about = nullptr;
        const auto bind = [&](auto& function, const char* symbol) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(
                SDL_LoadFunction(library, symbol));
            return function != nullptr;
        };
        if (bind(abi, "rzv_abi") && abi() == RZV_ABI && bind(about, "rzv_about") &&
            bind(api->open, "rzv_open") && bind(api->next, "rzv_next") &&
            bind(api->setSound, "rzv_set_sound") && bind(api->rewind, "rzv_rewind") &&
            bind(api->close, "rzv_close")) {
            log::info("Videos: {} ({})", name, about());
            api_ = std::move(api); // stays open: threads may outlive this
            return;
        }
        log::warn("Videos: {} is for another version of retroZ", name);
        SDL_UnloadObject(library);
    }
    log::info("Videos: retroz-video isn't installed; the library shows stills");
}

Videos::~Videos() {
    for (const auto& [file, player] : players_) stop(player);
    // A thread that waits for a slow disk is left to itself: it keeps what it uses.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    for (auto& [player, thread] : threads_) {
        while (!player->finished && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (player->finished)
            thread.join();
        else
            thread.detach();
    }
}

void Videos::stop(const std::shared_ptr<Player>& player) {
    log::debug("Videos: stopped {}", platform::pathToUtf8(player->file));
    {
        const std::lock_guard lock(player->mutex);
        player->stopping = true;
    }
    player->room.notify_all();
    if (heard_ == player.get()) {
        heard_ = nullptr;
        sound_->stop();
    }
}

// The reading thread. It has no access to the Videos, which may be gone before it.
void Videos::run(const std::shared_ptr<const Api>& api, const std::shared_ptr<Player>& player) {
    auto& p = *player;
    RzvVideo* video = api->open(platform::pathToUtf8(p.file).c_str());
    double offset = 0;      // what the times of this round are added to
    double last = -1;       // the last picture's
    double step = 1.0 / 30; // between the last two
    bool any = false;       // a picture in this round
    bool everAny = false;
    while (video && !p.stopping) {
        api->setSound(video, p.withSound ? 1 : 0);
        RzvData data;
        const int what = api->next(video, &data);
        if (what == RZV_PICTURE) {
            VideoPicture picture;
            {
                std::unique_lock lock(p.mutex);
                p.room.wait(lock, [&] { return p.stopping || p.pictures.size() < kAhead; });
                if (!p.spare.empty()) {
                    picture = std::move(p.spare.back());
                    p.spare.pop_back();
                }
            }
            if (p.stopping) break;
            picture.width = data.width;
            picture.height = data.height;
            picture.pixelAspect = data.pixel_aspect;
            picture.fullRange = data.full_range != 0;
            picture.bt709 = data.bt709 != 0;
            for (std::size_t i = 0; i < 3; ++i) {
                const int w = i == 0 ? data.width : (data.width + 1) / 2;
                const int h = i == 0 ? data.height : (data.height + 1) / 2;
                auto& plane = picture.planes[i];
                plane.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
                for (int y = 0; y < h; ++y) {
                    std::copy_n(data.plane[i] + static_cast<std::ptrdiff_t>(y) * data.stride[i], w,
                                plane.begin() + static_cast<std::ptrdiff_t>(y) * w);
                }
            }
            // Damaged files can have times that go back or leap.
            double time = offset + data.time;
            if (!(time > last && time < last + 10)) time = last + step;
            if (last >= 0) step = std::clamp(time - last, 0.001, 1.0);
            picture.time = last = time;
            any = everAny = true;
            const std::lock_guard lock(p.mutex);
            p.pictures.push_back(std::move(picture));
        } else if (what == RZV_SOUND) {
            Sound sound{offset + data.time, data.sample_rate, {}};
            sound.samples.assign(data.samples,
                                 data.samples + std::ptrdiff_t{2} * data.sample_count);
            const std::lock_guard lock(p.mutex);
            p.sounds.push_back(std::move(sound));
            if (p.sounds.size() > 256) p.sounds.pop_front(); // sound without pictures
        } else {
            // The end, or damage that can't be passed: what came before it plays again.
            if (!any || !api->rewind(video)) break;
            any = false;
            offset = last + step;
        }
    }
    if (video) api->close(video);
    {
        const std::lock_guard lock(p.mutex);
        p.broken = !everAny && !p.stopping;
    }
    p.finished = true;
}

void Videos::update(std::span<const Want> wants, std::uint64_t now) {
    playing_.clear();
    std::erase_if(threads_, [](auto& entry) {
        if (!entry.first->finished) return false;
        entry.second.join();
        return true;
    });
    if (!api_) return;

    // The ones to play, without those that can't be.
    std::vector<const Want*> chosen;
    for (const auto& want : wants) {
        if (chosen.size() == kMost) break;
        if (!broken_.contains(want.file)) chosen.push_back(&want);
    }
    const auto wanted = [&](const fs::path& file) {
        return std::ranges::any_of(chosen, [&](const Want* w) { return w->file == file; });
    };
    std::erase_if(since_, [&](const auto& entry) { return !wanted(entry.first); });
    std::erase_if(players_, [&](const auto& entry) {
        if (wanted(entry.first)) return false;
        stop(entry.second);
        return true;
    });

    for (const Want* want : chosen) {
        const auto since = since_.try_emplace(want->file, now).first->second;
        auto it = players_.find(want->file);
        if (it == players_.end()) {
            if (now - since < kDelayNs) continue;
            auto player = std::make_shared<Player>(want->file);
            player->withSound = want->sound && sound_;
            log::debug("Videos: playing {}", platform::pathToUtf8(want->file));
            threads_.emplace_back(player, std::thread(run, api_, player));
            it = players_.emplace(want->file, std::move(player)).first;
        }
        auto& player = *it->second;
        const bool hear = want->sound && sound_;
        player.withSound = hear;
        if (hear && heard_ != &player) {
            sound_->stop();
            heard_ = &player;
        } else if (!hear && heard_ == &player) {
            sound_->stop();
            heard_ = nullptr;
        }
        moveOn(player, now);
        if (player.revision > 0) playing_.push_back({want->file, &player.shown, player.revision});
    }

    // Broken ones are said once, and not tried again.
    std::erase_if(players_, [&](const auto& entry) {
        {
            const std::lock_guard lock(entry.second->mutex);
            if (!entry.second->broken) return false;
        }
        log::warn("Videos: {} can't be played", platform::pathToUtf8(entry.first));
        broken_.insert(entry.first);
        stop(entry.second);
        return true;
    });
}

void Videos::moveOn(Player& player, std::uint64_t now) {
    std::vector<Sound> due;
    double clock = 0;
    {
        const std::lock_guard lock(player.mutex);
        auto& pictures = player.pictures;
        if (player.revision == 0) {
            if (pictures.empty()) return;
            player.start = seconds(now) - pictures.front().time;
        } else if (!pictures.empty()) {
            const double late = seconds(now) - player.start - pictures.front().time;
            if (late > kLate) player.start += late;
        }
        clock = seconds(now) - player.start;
        // Half a millisecond is for rounding.
        while (!pictures.empty() && pictures.front().time <= clock + 0.0005) {
            std::swap(player.shown, pictures.front());
            if (player.spare.size() < kAhead) player.spare.push_back(std::move(pictures.front()));
            pictures.pop_front();
            player.revision = ++revision_;
        }
        auto& sounds = player.sounds;
        while (!sounds.empty() && sounds.front().time < clock + kSoundAhead) {
            due.push_back(std::move(sounds.front()));
            sounds.pop_front();
        }
    }
    player.room.notify_one();
    if (heard_ != &player) return;
    for (auto& sound : due) {
        // When it would be heard, against when its picture is shown.
        const double early = sound.time - (clock + sound_->queued());
        if (early < -kSoundSlip) continue;
        if (early > kSoundSlip) {
            const auto silence = static_cast<std::size_t>(early * sound.rate);
            sound.samples.insert(sound.samples.begin(), 2 * silence, 0.0f);
        }
        sound_->play(sound.samples, sound.rate);
    }
}

} // namespace retroz::library
