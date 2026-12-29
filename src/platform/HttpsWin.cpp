#include "platform/HttpsTransport.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <array>
#include <condition_variable>
#include <format>
#include <utility>

namespace retroz::platform {
namespace {

using Clock = std::chrono::steady_clock;

HttpsResponse winError(DWORD error) {
    if (error == ERROR_WINHTTP_TIMEOUT) return httpsError(HttpsError::Timeout);
    return httpsError(HttpsError::Transport, std::format("WinHTTP error {}", error));
}

struct InternetHandle {
    HINTERNET handle = nullptr;
    ~InternetHandle() {
        if (handle) WinHttpCloseHandle(handle);
    }
};

std::wstring wideUrl(const std::string& text) {
    const auto size = static_cast<int>(text.size());
    const int count =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (count == 0) return {};
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, result.data(),
                             count))
        return {};
    return result;
}

// The callback context and read buffer stay alive until WinHTTP reports that the closed
// request handle is done sending notifications.
class Request {
public:
    explicit Request(HINTERNET handle) : handle_(handle) {}
    Request(const Request&) = delete;
    Request& operator=(const Request&) = delete;
    ~Request() {
        WinHttpCloseHandle(handle_);
        if (callbacks_) {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return closed_; });
        }
    }

    HttpsResponse get(const HttpsRequest& request, std::stop_token stop) {
        const auto deadline = Clock::now() + request.timeout;
        const auto timeout = static_cast<int>(request.timeout.count());
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        DWORD features = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        auto context = reinterpret_cast<DWORD_PTR>(this);
        if (!WinHttpSetTimeouts(handle_, timeout, timeout, timeout, timeout) ||
            !WinHttpSetOption(handle_, WINHTTP_OPTION_REDIRECT_POLICY, &redirects,
                              sizeof(redirects)) ||
            !WinHttpSetOption(handle_, WINHTTP_OPTION_DISABLE_FEATURE, &features,
                              sizeof(features)) ||
            !WinHttpSetOption(handle_, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) {
            return winError(GetLastError());
        }
        const auto flags = WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE |
                           WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE |
                           WINHTTP_CALLBACK_FLAG_READ_COMPLETE |
                           WINHTTP_CALLBACK_FLAG_REQUEST_ERROR | WINHTTP_CALLBACK_FLAG_HANDLES;
        callbacks_ = WinHttpSetStatusCallback(handle_, callback, flags, 0) !=
                     WINHTTP_INVALID_STATUS_CALLBACK;
        if (!callbacks_) return winError(GetLastError());

        if (stop.stop_requested()) return httpsError(HttpsError::Cancelled);
        if (!WinHttpSendRequest(handle_, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA,
                                0, 0, context)) {
            return winError(GetLastError());
        }
        if (auto e = await(deadline, stop); e.error != HttpsError::None) return e;

        if (!WinHttpReceiveResponse(handle_, nullptr)) return winError(GetLastError());
        if (auto e = await(deadline, stop); e.error != HttpsError::None) return e;

        DWORD status = 0;
        DWORD size = sizeof(status);
        if (!WinHttpQueryHeaders(handle_, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                                 WINHTTP_NO_HEADER_INDEX)) {
            return winError(GetLastError());
        }

        HttpsResponse response{static_cast<unsigned>(status), {}, HttpsError::None, {}};
        while (!stop.stop_requested()) {
            if (!WinHttpReadData(handle_, buffer_.data(), static_cast<DWORD>(buffer_.size()),
                                 nullptr)) {
                return winError(GetLastError());
            }
            if (auto e = await(deadline, stop); e.error != HttpsError::None) return e;
            if (read_ == 0) return response;
            if (read_ > request.maxBytes - response.body.size())
                return httpsError(HttpsError::TooLarge);
            response.body.insert(response.body.end(), buffer_.data(), buffer_.data() + read_);
        }
        return httpsError(HttpsError::Cancelled);
    }

private:
    static void CALLBACK callback(HINTERNET, DWORD_PTR context, DWORD status, void* info,
                                  DWORD length) {
        if (!context) return;
        auto& self = *reinterpret_cast<Request*>(context);
        const std::scoped_lock lock(self.mutex_);
        switch (status) {
        case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING: self.closed_ = true; break;
        case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
            self.read_ = length;
            self.complete_ = true;
            break;
        case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: self.complete_ = true; break;
        case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
            self.error_ = static_cast<const WINHTTP_ASYNC_RESULT*>(info)->dwError;
            self.complete_ = true;
            break;
        default: return;
        }
        self.changed_.notify_all();
    }

    HttpsResponse await(Clock::time_point deadline, std::stop_token stop) {
        std::unique_lock lock(mutex_);
        if (!changed_.wait_until(lock, stop, deadline, [this] { return complete_; }))
            return httpsError(stop.stop_requested() ? HttpsError::Cancelled : HttpsError::Timeout);
        complete_ = false;
        if (stop.stop_requested()) return httpsError(HttpsError::Cancelled);
        return error_ ? winError(error_) : HttpsResponse{};
    }

    HINTERNET handle_;
    bool callbacks_ = false;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    bool complete_ = false;
    bool closed_ = false;
    DWORD error_ = 0;
    DWORD read_ = 0;
    std::array<std::uint8_t, 16 * 1024> buffer_{};
};

} // namespace

HttpsResponse httpsGet(const HttpsRequest& request, std::stop_token stop) {
    const auto url = wideUrl(request.url);
    if (url.empty()) return httpsError(HttpsError::InvalidRequest);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts) ||
        parts.nScheme != INTERNET_SCHEME_HTTPS || parts.dwHostNameLength == 0) {
        return httpsError(HttpsError::InvalidRequest);
    }

    const InternetHandle session{WinHttpOpen(L"retroZ", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS,
                                             WINHTTP_FLAG_ASYNC)};
    if (!session.handle) return winError(GetLastError());
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const InternetHandle connection{WinHttpConnect(session.handle, host.c_str(), parts.nPort, 0)};
    if (!connection.handle) return winError(GetLastError());
    std::wstring path =
        parts.dwUrlPathLength ? std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) : L"/";
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    if (const auto hash = path.find(L'#'); hash != std::wstring::npos) path.resize(hash);
    const auto handle =
        WinHttpOpenRequest(connection.handle, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!handle) return winError(GetLastError());
    return Request(handle).get(request, stop);
}

} // namespace retroz::platform
