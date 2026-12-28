#include "platform/HttpsTransport.h"

#include <algorithm>
#include <exception>
#include <string_view>
#include <utility>

namespace retroz::platform {
namespace {

bool validRequest(const HttpsRequest& request) {
    constexpr std::string_view scheme = "https://";
    const std::string_view url = request.url;
    if (!url.starts_with(scheme) || url.size() > 8192 ||
        request.timeout <= std::chrono::milliseconds::zero() ||
        request.timeout > std::chrono::minutes(15) || request.maxBytes == 0) {
        return false;
    }
    if (std::ranges::any_of(url,
                            [](unsigned char c) { return c <= 0x20 || c == 0x7f || c == '\\'; }))
        return false;
    const auto withoutScheme = url.substr(scheme.size());
    const auto authority = withoutScheme.substr(0, withoutScheme.find_first_of("/?#"));
    return !authority.empty() && authority.find('@') == std::string_view::npos;
}

} // namespace

HttpsResponse httpsError(HttpsError error, std::string message) {
    return {0, {}, error, std::move(message)};
}

HttpsJob::HttpsJob() : stop_(std::make_shared<std::stop_source>()) {}

HttpsJob::~HttpsJob() { cancel(); }

void HttpsJob::cancel() { stop_->request_stop(); }

std::optional<HttpsResponse> HttpsJob::takeResponse() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(response_, std::nullopt);
}

void HttpsJob::finish(HttpsResponse response) {
    const std::scoped_lock lock(mutex_);
    response_ = stop_->stop_requested() ? httpsError(HttpsError::Cancelled) : std::move(response);
}

HttpsClient::~HttpsClient() { setAllowed(false); }

void HttpsClient::setAllowed(bool allowed) {
    const std::scoped_lock lock(mutex_);
    allowed_ = allowed;
    if (allowed_) return;
    for (const auto& job : jobs_) {
        if (auto stop = job.lock()) stop->request_stop();
    }
    jobs_.clear();
}

std::unique_ptr<HttpsJob> HttpsClient::get(HttpsRequest request) {
    auto job = std::unique_ptr<HttpsJob>(new HttpsJob);
    const std::scoped_lock lock(mutex_);
    if (!allowed_) {
        job->finish(httpsError(HttpsError::Disabled));
    } else if (!validRequest(request)) {
        job->finish(httpsError(HttpsError::InvalidRequest));
    } else {
        std::erase_if(jobs_, [](const auto& weak) { return weak.expired(); });
        jobs_.push_back(job->stop_);
        job->thread_ = std::jthread([task = job.get(), request = std::move(request)] {
            try {
                task->finish(httpsGet(request, task->stop_->get_token()));
            } catch (const std::exception& e) {
                task->finish(httpsError(HttpsError::Transport, e.what()));
            }
        });
    }
    return job;
}

} // namespace retroz::platform
