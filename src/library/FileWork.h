#pragma once

#include "platform/Platform.h"
#include "util/Log.h"

#include <array>
#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

namespace retroz::library {

struct FileProgress {
    std::atomic<bool> cancel = false;
};

// Owns asynchronous file work. One cancelled operation can finish while the
// replacement starts. Further requests replace the pending one if both workers are busy.
// A job must own everything it uses, since a file provider can stay blocked after Quit.
template <typename Result, typename Progress = FileProgress>
class FileWork {
public:
    using Work = std::function<Result(Progress&)>;

    FileWork() = default;
    ~FileWork() {
        cancel();
        for (auto& worker : workers_) {
            if (!worker) continue;
            if (worker->state->done)
                worker->thread.join();
            else
                worker->thread.detach();
        }
    }
    FileWork(const FileWork&) = delete;
    FileWork& operator=(const FileWork&) = delete;

    void start(Work work) {
        cancel();
        current_ = std::make_shared<State>();
        pending_ = std::move(work);
        advance();
    }

    void cancel() {
        pending_ = {};
        if (!current_) return;
        current_->progress.cancel = true;
        for (auto& worker : workers_) {
            if (worker && worker->state == current_ && !current_->done)
                platform::cancelFileIo(worker->thread);
        }
        current_.reset();
    }

    bool running() const { return current_ && !current_->reported; }
    const Progress* progress() const { return current_ ? &current_->progress : nullptr; }

    std::optional<Result> poll() {
        advance();
        if (!running() || !current_->done) return std::nullopt;
        current_->reported = true;
        if (current_->error) {
            try {
                std::rethrow_exception(current_->error);
            } catch (const std::exception& error) {
                log::warn("File work failed: {}", error.what());
            } catch (...) {
                log::warn("File work failed");
            }
        }
        return std::exchange(current_->result, std::nullopt);
    }

private:
    struct State {
        Progress progress;
        std::optional<Result> result;
        std::exception_ptr error;
        std::atomic<bool> done = false;
        bool reported = false;
    };

    struct Worker {
        std::shared_ptr<State> state;
        std::thread thread;
    };

    void advance() {
        for (auto& worker : workers_) {
            if (worker && worker->state->done) {
                worker->thread.join();
                worker.reset();
            }
            if (worker || !pending_) continue;
            try {
                auto thread =
                    std::thread([state = current_, work = std::exchange(pending_, {})]() mutable {
                        try {
                            if (!state->progress.cancel) state->result = work(state->progress);
                        } catch (...) {
                            state->error = std::current_exception();
                        }
                        work = {};
                        state->done = true;
                    });
                worker.emplace(current_, std::move(thread));
            } catch (...) {
                current_->error = std::current_exception();
                current_->done = true;
            }
        }
    }

    std::array<std::optional<Worker>, 2> workers_;
    std::shared_ptr<State> current_;
    Work pending_;
};

} // namespace retroz::library
