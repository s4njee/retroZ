#include <doctest.h>

#include "TestUtil.h"
#include "video/ShaderPreset.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
namespace video = retroz::video;

TEST_CASE("a saved shader preset references the original through symlinked folders") {
    retroz::test::TempDir temp;
    const auto original = temp.path() / "presets" / "test.slangp";
    fs::create_directories(original.parent_path());
    std::ofstream(original) << "shaders = 0\n";
    fs::create_directories(temp.path() / "deep" / "er" / "tuned");

    // The link is at another depth than its target, so counting ".." lexically goes wrong.
    std::error_code ec;
    fs::create_directory_symlink(temp.path() / "deep" / "er" / "tuned", temp.path() / "link", ec);
    if (ec) return; // Windows needs a privilege to create symlinks

    const auto dest = temp.path() / "link" / "tuned.slangp";
    REQUIRE(video::writeShaderOverride(dest, original, {}).empty());

    std::ifstream in(dest);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    const auto open = text.find('"');
    const auto close = text.find('"', open + 1);
    REQUIRE(close != std::string::npos);
    const fs::path reference = text.substr(open + 1, close - open - 1);
    CHECK(reference.is_relative());
    CHECK(fs::equivalent(fs::canonical(dest.parent_path()) / reference, original, ec));
    CHECK_FALSE(ec);
}
