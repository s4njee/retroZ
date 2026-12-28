#include "TestUtil.h"
#include "emu/CoreCatalog.h"
#include "platform/Platform.h"
#include "platform/Signatures.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <chrono>
#include <thread>

namespace emu = retroz::emu;
namespace net = retroz::platform;
namespace file = retroz::file;
namespace fs = std::filesystem;

TEST_CASE("a signed core list is platform specific and rejects modified metadata") {
    const fs::path fixtures = fs::path(RETROZ_TEST_CORE_CATALOG_DIR);
    const auto key = file::readAll(
        fixtures / (net::currentOs() == net::Os::MacOS ? "public-macos.der" : "public.der"));
    REQUIRE(key);
    emu::CoreCatalog catalog;
    CHECK_FALSE(catalog.load(fixtures, "unexpected-platform", *key).empty());
    CHECK(catalog.empty());
    REQUIRE(catalog.load(fixtures, "test-platform", *key).empty());
    REQUIRE(catalog.find("testcore"));
    CHECK(catalog.find("testcore")->asksLicense());
    CHECK(catalog.licenseText(*catalog.find("testcore")).has_value());

    auto data = file::readAll(fixtures / "core-catalog.ini");
    const auto signature = file::readAll(fixtures / "core-catalog.sig");
    REQUIRE(data);
    REQUIRE(signature);
    data->back() = 'X';
    retroz::test::TempDir tmp;
    REQUIRE(file::writeAtomic(tmp / "core-catalog.ini", *data).empty());
    REQUIRE(file::writeAtomic(tmp / "core-catalog.sig", *signature).empty());
    CHECK_FALSE(catalog.load(tmp.path(), "test-platform", *key).empty());
    CHECK(catalog.empty());
}

TEST_CASE(
    "core installs verify the license, whole archive and individual binary before replacing it") {
    const fs::path fixtures = fs::path(RETROZ_TEST_CORE_CATALOG_DIR);
    const auto key = file::readAll(
        fixtures / (net::currentOs() == net::Os::MacOS ? "public-macos.der" : "public.der"));
    REQUIRE(key);
    emu::CoreCatalog catalog;
    REQUIRE(catalog.load(fixtures, "test-platform", *key).empty());
    REQUIRE(catalog.find("testcore"));
    const auto core = *catalog.find("testcore");
    const auto license = catalog.licenseText(core);
    const auto archive = file::readAll(fixtures / "core.zip");
    REQUIRE(license);
    REQUIRE(archive);

    retroz::test::TempDir tmp;
    const auto path = tmp / retroz::systems::coreFileName(core.name, net::currentOs());
    const auto old = retroz::test::bytes("existing core");
    REQUIRE(file::writeAtomic(path, old).empty());
    auto damaged = *archive;
    damaged.back() ^= 1;
    CHECK_FALSE(
        emu::installCore(core, {200, damaged, net::HttpsError::None, {}}, *license, tmp.path())
            .empty());
    CHECK(file::readAll(path) == old);
    CHECK_FALSE(
        emu::installCore(core, {200, *archive, net::HttpsError::None, {}}, {}, tmp.path()).empty());
    auto wrongBinary = core;
    wrongBinary.binarySha256.assign(64, '0');
    CHECK_FALSE(emu::installCore(wrongBinary, {200, *archive, net::HttpsError::None, {}}, *license,
                                 tmp.path())
                    .empty());
    CHECK(file::readAll(path) == old);

    REQUIRE(emu::installCore(core, {200, *archive, net::HttpsError::None, {}}, *license, tmp.path())
                .empty());
    const auto installed = file::readAll(path);
    REQUIRE(installed);
    CHECK(net::sha256Hex(*installed) == core.binarySha256);
    CHECK(file::readAll(tmp / "core-licenses/testcore.txt") == license);
}

TEST_CASE("an explicit live check installs a core from a packaged signed list") {
    if (!SDL_getenv("RETROZ_TEST_LIVE_CORE_DOWNLOAD")) return;
    retroz::test::TempDir tmp;
    emu::CoreDownloads downloads;
    CHECK_FALSE(downloads.start("gambatte", tmp.path()).empty());
    downloads.setAllowed(true);
    const auto* core = downloads.catalog().find("gambatte");
    REQUIRE(core);
    REQUIRE_MESSAGE(downloads.start(core->name, tmp.path()).empty(), "could not start download");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    while (downloads.busy() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    REQUIRE_FALSE(downloads.busy());
    auto message = downloads.takeMessage();
    REQUIRE(message);
    INFO(*message);
    const auto binary =
        file::readAll(tmp / retroz::systems::coreFileName(core->name, net::currentOs()));
    REQUIRE(binary);
    CHECK(net::sha256Hex(*binary) == core->binarySha256);
}
