#include "platform/HttpsTransport.h"

#include <curl/curl.h>

#include <exception>
#include <utility>

namespace retroz::platform {
namespace {

struct Download {
    std::size_t limit;
    std::vector<std::uint8_t> data;
    HttpsError error = HttpsError::None;
};

std::size_t append(char* bytes, std::size_t size, std::size_t n, void* context) {
    auto& download = *static_cast<Download*>(context);
    if (size > 0 && n > (download.limit - download.data.size()) / size) {
        download.error = HttpsError::TooLarge;
        return 0;
    }
    const auto count = size * n;
    try {
        const auto* first = reinterpret_cast<std::uint8_t*>(bytes);
        download.data.insert(download.data.end(), first, first + count);
        return count;
    } catch (const std::exception&) {
        download.error = HttpsError::Transport;
        return 0;
    }
}

class MultiRequest {
public:
    explicit MultiRequest(std::size_t limit)
        : download_{limit, {}}, multi_(curl_multi_init()), easy_(curl_easy_init()) {}
    ~MultiRequest() {
        if (added_) curl_multi_remove_handle(multi_, easy_);
        if (easy_) curl_easy_cleanup(easy_);
        if (multi_) curl_multi_cleanup(multi_);
    }
    MultiRequest(const MultiRequest&) = delete;
    MultiRequest& operator=(const MultiRequest&) = delete;

    HttpsResponse get(const HttpsRequest& request, std::stop_token stop) {
        if (!multi_ || !easy_)
            return httpsError(HttpsError::Transport, "Could not initialize curl");
        curl_easy_setopt(easy_, CURLOPT_URL, request.url.c_str());
#if LIBCURL_VERSION_NUM >= 0x075500
        if (curl_easy_setopt(easy_, CURLOPT_PROTOCOLS_STR, "https") != CURLE_OK)
            return httpsError(HttpsError::Transport, "Could not restrict curl to HTTPS");
#else
        if (curl_easy_setopt(easy_, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS) != CURLE_OK)
            return httpsError(HttpsError::Transport, "Could not restrict curl to HTTPS");
#endif
        curl_easy_setopt(easy_, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(easy_, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(easy_, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(easy_, CURLOPT_USERAGENT, "retroZ");
        curl_easy_setopt(easy_, CURLOPT_TIMEOUT_MS, static_cast<long>(request.timeout.count()));
        curl_easy_setopt(easy_, CURLOPT_WRITEFUNCTION, append);
        curl_easy_setopt(easy_, CURLOPT_WRITEDATA, &download_);

        auto err = curl_multi_add_handle(multi_, easy_);
        if (err != CURLM_OK) return httpsError(HttpsError::Transport, curl_multi_strerror(err));
        added_ = true;
        int running = 0;
        while (!stop.stop_requested()) {
            err = curl_multi_perform(multi_, &running);
            if (err != CURLM_OK) return httpsError(HttpsError::Transport, curl_multi_strerror(err));
            if (!running) return completed();
            err = curl_multi_poll(multi_, nullptr, 0, 100, nullptr);
            if (err != CURLM_OK) return httpsError(HttpsError::Transport, curl_multi_strerror(err));
        }
        return httpsError(HttpsError::Cancelled);
    }

private:
    HttpsResponse completed() {
        int queued = 0;
        const auto* message = curl_multi_info_read(multi_, &queued);
        if (!message || message->msg != CURLMSG_DONE)
            return httpsError(HttpsError::Transport, "curl did not complete the request");
        if (download_.error != HttpsError::None) return httpsError(download_.error);
        const auto result = message->data.result;
        if (result == CURLE_OPERATION_TIMEDOUT) return httpsError(HttpsError::Timeout);
        if (result != CURLE_OK)
            return httpsError(HttpsError::Transport, curl_easy_strerror(result));
        long status = 0;
        curl_easy_getinfo(easy_, CURLINFO_RESPONSE_CODE, &status);
        return {static_cast<unsigned>(status), std::move(download_.data), HttpsError::None, {}};
    }

    Download download_;
    CURLM* multi_;
    CURL* easy_;
    bool added_ = false;
};

} // namespace

HttpsResponse httpsGet(const HttpsRequest& request, std::stop_token stop) {
    // Called only on the first explicit request. curl's initialization is process-wide.
    static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (initialized != CURLE_OK)
        return httpsError(HttpsError::Transport, curl_easy_strerror(initialized));
    return MultiRequest{request.maxBytes}.get(request, stop);
}

} // namespace retroz::platform
