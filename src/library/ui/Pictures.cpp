#include "library/ui/Pictures.h"

#include "library/ui/StbImageConfig.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <memory>

namespace fs = std::filesystem;

namespace retroz::library::ui {
namespace {

constexpr std::uintmax_t kBiggestFile = 64 * 1024 * 1024;
constexpr unsigned kThreads = 2;

std::optional<video::Frame> readPicture(const fs::path& file) {
    const auto info = platform::fileInfo(file);
    if (!info || info->directory || !info->local || info->size > kBiggestFile) return {};
    const platform::NoDownloads guard;
    const auto bytes = file::readAll(file);
    if (!bytes) return {};
    return decodePicture(*bytes);
}

} // namespace

std::optional<video::Frame> decodePicture(std::span<const std::uint8_t> bytes) {
    if (bytes.empty() || bytes.size() > kBiggestFile) return {};
    int width = 0, height = 0, channels = 0;
    const std::unique_ptr<stbi_uc, void (*)(void*)> pixels(
        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height,
                              &channels, 4),
        stbi_image_free);
    if (!pixels || width <= 0 || height <= 0) return {};
    video::Frame out;
    out.width = static_cast<unsigned>(width);
    out.height = static_cast<unsigned>(height);
    const std::size_t count = std::size_t{out.width} * out.height;
    out.pixels.reserve(count);
    const stbi_uc* const end = pixels.get() + count * 4;
    for (const stbi_uc* p = pixels.get(); p != end; p += 4) {
        out.pixels.push_back(
            static_cast<std::uint32_t>(p[3]) << 24u | static_cast<std::uint32_t>(p[0]) << 16u |
            static_cast<std::uint32_t>(p[1]) << 8u | static_cast<std::uint32_t>(p[2]));
    }
    return out;
}

video::Frame resize(const video::Frame& picture, Size size) {
    video::Frame out;
    if (picture.width == 0 || picture.height == 0 || size.w <= 0 || size.h <= 0) return out;
    out.width = static_cast<unsigned>(size.w);
    out.height = static_cast<unsigned>(size.h);
    if (out.width == picture.width && out.height == picture.height) return picture;
    out.pixels.resize(std::size_t{out.width} * out.height);

    // In units of 1/to of a source pixel, one result pixel covers `from` units, and every overlap
    // is a whole number: first across, then down.
    struct Sum {
        std::uint64_t a = 0, r = 0, g = 0, b = 0; // colours times alpha
    };
    std::vector<Sum> across(out.width), down(out.width);
    const std::uint64_t w = picture.width, h = picture.height, area = w * h;
    std::uint64_t acrossRow = std::numeric_limits<std::uint64_t>::max();
    for (std::uint64_t y = 0; y < out.height; ++y) {
        std::ranges::fill(down, Sum{});
        const std::uint64_t top = y * h, bottom = top + h;
        for (std::uint64_t sy = top / out.height; sy * out.height < bottom; ++sy) {
            const std::uint64_t rows =
                std::min(bottom, (sy + 1) * out.height) - std::max(top, sy * out.height);
            if (sy != acrossRow) {
                acrossRow = sy;
                const auto* from = picture.pixels.data() + sy * w;
                for (std::uint64_t x = 0; x < out.width; ++x) {
                    Sum sum;
                    const std::uint64_t left = x * w, right = left + w;
                    for (std::uint64_t sx = left / out.width; sx * out.width < right; ++sx) {
                        const std::uint64_t part =
                            std::min(right, (sx + 1) * out.width) - std::max(left, sx * out.width);
                        const std::uint32_t p = from[sx];
                        const std::uint64_t alpha = part * (p >> 24u);
                        sum.a += alpha;
                        sum.r += alpha * (p >> 16u & 0xFFu);
                        sum.g += alpha * (p >> 8u & 0xFFu);
                        sum.b += alpha * (p & 0xFFu);
                    }
                    across[x] = sum;
                }
            }
            for (std::size_t x = 0; x < out.width; ++x) {
                down[x].a += across[x].a * rows;
                down[x].r += across[x].r * rows;
                down[x].g += across[x].g * rows;
                down[x].b += across[x].b * rows;
            }
        }
        auto* to = out.pixels.data() + y * out.width;
        for (std::size_t x = 0; x < out.width; ++x) {
            const Sum& s = down[x];
            if (s.a == 0) continue;
            const auto colour = [&](std::uint64_t c) {
                return static_cast<std::uint32_t>((c + s.a / 2) / s.a);
            };
            to[x] = static_cast<std::uint32_t>((s.a + area / 2) / area) << 24u |
                    colour(s.r) << 16u | colour(s.g) << 8u | colour(s.b);
        }
    }
    return out;
}

Pictures::Pictures(std::size_t budget, Read read)
    : budget_(budget), jobs_(std::make_shared<Jobs>()) {
    jobs_->read = read ? std::move(read) : readPicture;
}

Pictures::~Pictures() {
    bool busy;
    {
        const std::lock_guard lock(jobs_->mutex);
        jobs_->stop = true;
        busy = jobs_->busy != 0;
    }
    jobs_->wake.notify_all();
    for (auto& thread : threads_) {
        if (busy) {
            // A provider may hold a read past Quit. The threads own the queue until they return.
            platform::cancelFileIo(thread);
            thread.detach();
        } else {
            thread.join();
        }
    }
}

Pictures::Found Pictures::get(const fs::path& file, Size box) {
    if (file.empty() || box.w <= 0 || box.h <= 0) return {nullptr, true};
    const auto [it, isNew] = entries_.try_emplace({file, box});
    Entry& entry = it->second;
    entry.used = drawing_;
    if (entry.ready) {
        if (entry.picture.pixels.empty()) return {nullptr, true};
        return {&entry.picture, false};
    }
    {
        const std::lock_guard lock(jobs_->mutex);
        // One that a thread is working on isn't in the list any more, and isn't put back.
        if (const auto job = jobs_->wanted.find(it->first); job != jobs_->wanted.end())
            job->second = drawing_;
        else if (isNew)
            jobs_->wanted.emplace(it->first, drawing_);
        if (threads_.empty()) {
            for (unsigned i = 0; i < kThreads; ++i)
                threads_.emplace_back([jobs = jobs_] { jobs->work(); });
        }
    }
    jobs_->wake.notify_one();
    for (auto other = entries_.lower_bound({file, Size{}});
         other != entries_.end() && other->first.first == file; ++other) {
        if (!other->second.ready) continue;
        other->second.used = drawing_;
        if (other->second.picture.pixels.empty()) return {nullptr, true};
        return {&other->second.picture, false};
    }
    return {};
}

void Pictures::beginDrawing() {
    {
        const std::lock_guard lock(jobs_->mutex);
        std::erase_if(jobs_->wanted, [&](const auto& job) { return job.second < drawing_; });
    }
    std::size_t size = 0;
    std::vector<std::pair<std::uint64_t, const Key*>> old;
    for (const auto& [key, entry] : entries_) {
        size += entry.picture.pixels.size() * sizeof(std::uint32_t);
        if (entry.used < drawing_) old.emplace_back(entry.used, &key);
    }
    ++drawing_;
    std::ranges::sort(old, {}, &std::pair<std::uint64_t, const Key*>::first);
    for (const auto& [used, key] : old) {
        const auto it = entries_.find(*key);
        if (it->second.ready && size <= budget_) continue;
        size -= it->second.picture.pixels.size() * sizeof(std::uint32_t);
        entries_.erase(it);
    }
}

bool Pictures::poll() {
    std::vector<std::pair<Key, video::Frame>> made;
    {
        const std::lock_guard lock(jobs_->mutex);
        made.swap(jobs_->made);
    }
    bool shown = false;
    for (auto& [key, picture] : made) {
        if (picture.pixels.empty()) log::warn("Could not read {}", platform::pathToUtf8(key.first));
        const auto [it, isNew] = entries_.try_emplace(std::move(key));
        if (isNew) it->second.used = drawing_ - 1;
        it->second.picture = std::move(picture);
        it->second.ready = true;
        shown = shown || !isNew;
    }
    return shown;
}

void Pictures::waitForAll() {
    std::unique_lock lock(jobs_->mutex);
    jobs_->idle.wait(lock, [&] { return jobs_->wanted.empty() && jobs_->busy == 0; });
}

// Takes the job that was asked for last: what is on screen now.
bool Pictures::Jobs::take(std::unique_lock<std::mutex>& lock, Key& job) {
    wake.wait(lock, [&] { return stop || !wanted.empty(); });
    if (stop) return false;
    const auto it =
        std::ranges::max_element(wanted, {}, &std::pair<const Key, std::uint64_t>::second);
    job = it->first;
    wanted.erase(it);
    ++busy;
    return true;
}

void Pictures::Jobs::work() {
    // The same file is often wanted in two sizes, one after the other.
    fs::path lastFile;
    std::optional<video::Frame> last;
    Key job;
    std::unique_lock lock(mutex);
    while (take(lock, job)) {
        lock.unlock();
        if (job.first != lastFile || !last) {
            lastFile = job.first;
            last = read(job.first);
        }
        video::Frame picture;
        if (last) {
            const Size has{static_cast<int>(last->width), static_cast<int>(last->height)};
            picture = resize(*last, fitted(has, job.second));
        }
        lock.lock();
        if (stop) return;
        made.emplace_back(std::move(job), std::move(picture));
        --busy;
        if (wanted.empty() && busy == 0) idle.notify_all();
    }
}

} // namespace retroz::library::ui
