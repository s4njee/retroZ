// Stands in for Skyscraper in the tests: takes the arguments retroZ gives, prints what version
// 3.21.2 prints, and writes the same files. It never goes online. What a game's file holds says
// what happens with it:
//   nothing special   found
//   "unknown"         ScreenScraper doesn't have it
//   "limit"           the daily limit is reached
//   "anonymous"       so it is, and there is no account in the settings
//   "account"         ScreenScraper wants an account
//   "login"           the account is refused, before the first game
//   "down"            no proper answer
//   "slow"            found after ten seconds, or as soon as it is told to stop
//   "crash"           Skyscraper ends at once
#include "platform/Platform.h"

#include <SDL3/SDL_main.h>
#include <SDL3/SDL_stdinc.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using retroz::platform::pathFromUtf8;
using retroz::platform::pathToUtf8;

namespace {

volatile std::sig_atomic_t interrupted = 0;
void onInterrupt(int) { interrupted = 1; }

std::string contents(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string escaped(std::string text) {
    for (std::size_t at = 0; (at = text.find('&', at)) != std::string::npos; at += 5) {
        text.replace(at, 1, "&amp;");
    }
    return text;
}

// A PNG of one grey pixel.
constexpr unsigned char kPicture[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
    0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x00,
    0x00, 0x3A, 0x7E, 0x9B, 0x55, 0x00, 0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78,
    0xDA, 0x63, 0x68, 0x00, 0x00, 0x00, 0x82, 0x00, 0x81, 0xDA, 0x45, 0x08, 0x3B, 0x00,
    0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

void writePicture(const fs::path& file) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(kPicture), sizeof kPicture);
}

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, onInterrupt);
    std::map<std::string, std::string, std::less<>> options;
    std::vector<fs::path> games;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.starts_with('-') && i + 1 < argc)
            options[arg] = argv[++i];
        else
            games.push_back(pathFromUtf8(arg));
    }
    // Every run leaves its arguments for the test to look at.
    if (const char* log = SDL_getenv("RETROZ_TEST_SKYSCRAPER_LOG")) {
        std::ofstream out(pathFromUtf8(log), std::ios::app);
        for (int i = 1; i < argc; ++i) out << (i > 1 ? "|" : "") << argv[i];
        out << "\n";
    }
    const bool lookUp = options.contains("-s");
    const bool videos = options["--flags"].find("videos") != std::string::npos;
    const bool pictures = options["--flags"].find("nocovers") == std::string::npos;
    const auto cache = pathFromUtf8(options["-d"]), media = pathFromUtf8(options["-o"]);
    std::printf("\033[1;34m Running Skyscraper v3.21.2 by Gemba \033[0m\n");
    std::printf("Platform:         '\033[1;32m%s\033[0m'\n", options["-p"].c_str());

    if (lookUp) {
        fs::create_directories(cache);
        for (const auto& game : games) {
            if (contents(game) == "crash") {
                std::printf("Something is wrong with this game.\n");
                return 1;
            }
            if (contents(game) == "anonymous") {
                std::printf("\033[1;33mForcing 1 thread as this is the anonymous limit in the "
                            "ScreenScraper scraping module. Sign up for an account at "
                            "https://www.screenscraper.fr and support them to gain more threads. "
                            "Then use the credentials with Skyscraper using the '-u user:password' "
                            "command line option or by setting 'userCreds=\"user:password\"' in "
                            "'/home/me/.skyscraper/config.ini'.\033[0m\n\n");
            }
            if (contents(game) == "login") {
                std::printf("\033[0;31mScreenScraper login error! Please verify that you've "
                            "entered your credentials correctly in "
                            "'/home/me/.skyscraper/config.ini'. It needs to look EXACTLY like "
                            "this, but with your USER and PASS:\033[0m\n");
            }
        }
        std::printf("Starting scraping run on \033[1;32m%zu\033[0m files using \033[1;32m1\033[0m "
                    "thread.\n\n",
                    games.size());
    }
    std::string list = "<?xml version=\"1.0\"?>\n<gameList>\n";
    int at = 0, found = 0, missed = 0;
    for (const auto& game : games) {
        const std::string kind = contents(game), name = pathToUtf8(game.stem());
        const auto known = cache / pathFromUtf8(name + ".txt");
        ++at;
        bool ok = lookUp ? true : fs::exists(known);
        bool end = false;
        if (lookUp && kind == "unknown") ok = false;
        if (lookUp && (kind == "limit" || kind == "anonymous")) {
            std::printf("\033[1;31mYour daily ScreenScraper request limit has been reached, "
                        "exiting nicely...\033[0m\n\n");
            ok = false;
            end = true;
        }
        if (lookUp && kind == "account") {
            std::printf("\033[1;31mThe screenscraper service is currently closed or too busy to "
                        "handle requests from unregistered and inactive users. Sign up for an "
                        "account at https://www.screenscraper.fr and contribute to gain more "
                        "threads. Then use the credentials with Skyscraper using the '-u "
                        "user:pass' command line option or by setting 'userCreds=\"user:pass\"' "
                        "in '/home/me/.skyscraper/config.ini'.\033[0m\n\n");
            ok = false;
            end = true;
        }
        if (lookUp && kind == "down") {
            std::printf("\033[1;31mScreenScraper APIv2 returned invalid / empty Json. Their "
                        "servers are probably down. Please try again later or use a different "
                        "scraping module with '-s MODULE'.\033[0m\n");
            ok = false;
        }
        for (int i = 0; lookUp && kind == "slow" && i < 1000 && !interrupted; ++i) {
            if (i == 0) std::fflush(stdout);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (ok) {
            ++found;
            if (lookUp) std::ofstream(known) << name;
            std::printf("\033[0;32m#%d/%zu\033[0m \033[1;33m(T1)\033[0m \033[1;34m---- Game '%s' "
                        "found! :) ----\033[0m\n",
                        at, games.size(), name.c_str());
        } else {
            ++missed;
            std::printf("\033[0;32m#%d/%zu\033[0m \033[1;33m(T1)\033[0m \033[1;33m---- Game '%s' "
                        "not found :( ----\033[0m\n\n",
                        at, games.size(), name.c_str());
        }
        std::printf("\033[1;34m#%d/%zu\033[0m, (\033[1;32m%d\033[0m/\033[1;33m%d\033[0m)\n", at,
                    games.size(), found, missed);
        std::printf("Elapsed time   : \033[1;33m00:00:17\033[0m\n\n");
        if (!lookUp && ok) {
            const auto file = escaped(pathToUtf8(fs::absolute(game)));
            list += "  <game>\n    <path>" + file + "</path>\n    <name>" + escaped(name) +
                    " &amp; Friends</name>\n";
            if (pictures) {
                const auto imageName = pathFromUtf8(name + ".png");
                const auto screenshot = media / "screenshots" / imageName;
                const auto cover = media / "covers" / imageName;
                writePicture(screenshot);
                writePicture(cover);
                list += "    <thumbnail>" + escaped(pathToUtf8(cover)) +
                        "</thumbnail>\n    <image>" + escaped(pathToUtf8(screenshot)) +
                        "</image>\n";
            }
            if (videos) {
                const auto clip = media / "videos" / pathFromUtf8(name + ".mp4");
                fs::create_directories(clip.parent_path());
                std::ofstream(clip) << "video";
                list += "    <video>" + escaped(pathToUtf8(clip)) + "</video>\n";
            }
            list += "    <releasedate>19940401T000000</releasedate>\n  </game>\n";
        }
        if (end || interrupted) break;
    }
    if (lookUp) {
        std::printf("\033[1;34m---- Resource gathering run completed! YAY! ----\033[0m\n");
    } else {
        list += "</gameList>\n";
        const auto folder = pathFromUtf8(options["-g"]);
        fs::create_directories(folder);
        std::ofstream(folder / "gamelist.xml") << list;
        std::printf("\033[1;34m---- Game list generation run completed! YAY! ----\033[0m\n");
    }
    return 0;
}
