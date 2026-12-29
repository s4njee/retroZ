#include "platform/Https.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <chrono>
#include <thread>

namespace net = retroz::platform;
using namespace std::chrono_literals;

namespace {

net::HttpsResponse response(net::HttpsJob& job) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    do {
        if (auto result = job.takeResponse()) return std::move(*result);
        std::this_thread::sleep_for(5ms);
    } while (std::chrono::steady_clock::now() < deadline);
    FAIL("The HTTPS request didn't complete");
    return {};
}

} // namespace

TEST_CASE("HTTPS: access is off by default and URL credentials are rejected") {
    net::HttpsClient client;
    CHECK(response(*client.get({"https://127.0.0.1/"})).error == net::HttpsError::Disabled);

    client.setAllowed(true);
    for (const auto* url : {"http://127.0.0.1/", "file:///etc/hosts",
                            "https://user:pass@127.0.0.1/", "https://", "https://127.0.0.1/\n"}) {
        CAPTURE(url);
        CHECK(response(*client.get({url})).error == net::HttpsError::InvalidRequest);
    }
    CHECK(response(*client.get({"https://127.0.0.1/", 0})).error ==
          net::HttpsError::InvalidRequest);
}

TEST_CASE("HTTPS: the platform rejects an untrusted local TLS certificate") {
    const char* url = SDL_getenv("RETROZ_TEST_UNTRUSTED_TLS");
    if (!url) return;
    net::HttpsClient client;
    client.setAllowed(true);
    const auto result = response(*client.get({url, 1024, 2s}));
    CHECK(result.error == net::HttpsError::Transport);
    CHECK(result.body.empty());
    CHECK_FALSE(result.ok());
}

TEST_CASE("HTTPS: a stalled local handshake times out or can be cancelled") {
    const char* url = SDL_getenv("RETROZ_TEST_STALLED_TLS");
    if (!url) return;
    net::HttpsClient client;
    client.setAllowed(true);
    const auto timed = response(*client.get({url, 1024, 500ms}));
    INFO(timed.message);
    CHECK(timed.error == net::HttpsError::Timeout);

    auto job = client.get({url, 1024, 10s});
    std::this_thread::sleep_for(100ms);
    client.setAllowed(false);
    client.setAllowed(true);
    const auto result = response(*job);
    INFO(result.message);
    CHECK(result.error == net::HttpsError::Cancelled);
    CHECK(result.body.empty());
}
