#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace retroz::platform {

struct HttpsRequest {
    std::string url;
    std::size_t maxBytes = 4 * 1024 * 1024;
    std::chrono::milliseconds timeout = std::chrono::seconds(30);
};

enum class HttpsError { None, Disabled, InvalidRequest, Cancelled, Timeout, TooLarge, Transport };

struct HttpsResponse {
    unsigned status = 0;
    std::vector<std::uint8_t> body;
    HttpsError error = HttpsError::None;
    std::string message;

    bool ok() const { return error == HttpsError::None && status >= 200 && status < 300; }
};

// A request runs off the caller's thread. Cancel asks it to stop without waiting; destruction
// cancels and joins it. A cancelled or failed transfer never returns a partial body.
class HttpsJob {
public:
    ~HttpsJob();
    HttpsJob(const HttpsJob&) = delete;
    HttpsJob& operator=(const HttpsJob&) = delete;

    void cancel();
    std::optional<HttpsResponse> takeResponse();

private:
    friend class HttpsClient;
    HttpsJob();
    void finish(HttpsResponse response);

    std::mutex mutex_;
    std::optional<HttpsResponse> response_;
    std::shared_ptr<std::stop_source> stop_;
    std::jthread thread_;
};

// Network access starts disabled. Call get only in response to a player action. Disabling the
// client cancels jobs already in progress, even if access is immediately enabled again.
class HttpsClient {
public:
    ~HttpsClient();
    void setAllowed(bool allowed);
    std::unique_ptr<HttpsJob> get(HttpsRequest request);

private:
    std::mutex mutex_;
    bool allowed_ = false;
    std::vector<std::weak_ptr<std::stop_source>> jobs_;
};

} // namespace retroz::platform
