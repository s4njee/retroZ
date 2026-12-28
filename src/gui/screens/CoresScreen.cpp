#include "gui/screens/CoresScreen.h"

#include "emu/CoreCatalog.h"
#include "gui/Gui.h"
#include "gui/screens/Screens.h"
#include "platform/Signatures.h"
#include "util/File.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::gui {
namespace {

constexpr int kCoreRows = 10;
constexpr int kLicenseRows = 14;
constexpr int kLineWidth = 36;
constexpr std::array<std::string_view, 1> kSgb{"bsnes"};

std::span<const std::string_view> choices(std::size_t i) {
    const auto all = systems::all();
    return i < all.size() ? std::span(all[i].cores) : std::span<const std::string_view>(kSgb);
}

std::vector<std::string> wrapLicense(std::span<const std::uint8_t> bytes) {
    std::vector<std::string> lines;
    std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    while (!text.empty()) {
        auto line = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(line.size() + 1, text.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        while (line.size() > kLineWidth) {
            const auto space = line.rfind(' ', kLineWidth);
            const auto size = space > 0 && space < line.size() ? space : std::size_t(kLineWidth);
            lines.emplace_back(line.substr(0, size));
            line.remove_prefix(size);
            if (line.starts_with(' ')) line.remove_prefix(1);
        }
        lines.emplace_back(line);
    }
    return lines;
}

} // namespace

void CoresScreen::opened(Gui& gui) {
    licenseLines_.clear();
    status_.clear();
    select(gui, 0);
}

void CoresScreen::select(Gui& gui, int index) {
    selected_ = std::clamp(index, 0, static_cast<int>(systems::all().size()));
    if (selected_ < first_) first_ = selected_;
    if (selected_ >= first_ + kCoreRows) first_ = selected_ - kCoreRows + 1;
    auto* downloads = gui.host().coreDownloads();
    if (!downloads) {
        name_.clear();
        found_ = "NOT INSTALLED";
        version_.clear();
        license_.clear();
        installed_ = false;
        return;
    }
    auto paths = platform::coreSearchPaths();
    if (!gui.settings().paths.cores.empty()) {
        paths.insert(paths.begin(), platform::pathFromUtf8(gui.settings().paths.cores));
    }
    const auto prefs = choices(static_cast<std::size_t>(selected_));
    const auto os = platform::currentOs();
    const auto installed = systems::findCore(prefs, paths, os);
    const auto* core = downloads->catalog().find(prefs.front());
    if (installed) {
        for (const auto candidate : prefs) {
            if (installed->filename() != systems::coreFileName(candidate, os)) continue;
            if (const auto* existing = downloads->catalog().find(candidate)) core = existing;
            break;
        }
    }
    name_ = core ? core->name : "";
    installed_ = installed.has_value();
    found_ = installed ? platform::pathToUtf8(installed->filename()) : "NOT INSTALLED";
    version_.clear();
    license_.clear();
    if (!core) return;
    license_ = core->license;
    if (!installed) {
        version_ = core->version;
        return;
    }
    if (installed->filename() != systems::coreFileName(core->name, os)) return;
    std::error_code ec;
    const auto size = fs::file_size(*installed, ec);
    if (ec || size > 256 * 1024 * 1024) return;
    const auto bytes = file::readAll(*installed);
    // Signing a bundled macOS library changes the original buildbot hash.
    auto executable = platform::executableDir();
    if (executable.filename().empty()) executable = executable.parent_path();
    const auto bundle = executable.parent_path() / "PlugIns" / "cores";
    if ((os == platform::Os::MacOS && fs::equivalent(installed->parent_path(), bundle, ec)) ||
        (bytes && platform::sha256Hex(*bytes) == core->binarySha256)) {
        version_ = core->version;
    } else {
        version_ = "LOCAL BUILD";
    }
}

void CoresScreen::action(Gui& gui, bool confirmed) {
    auto* downloads = gui.host().coreDownloads();
    if (!downloads) return;
    if (downloads->busy()) {
        downloads->cancel();
        return;
    }
    const auto* core = downloads->catalog().find(name_);
    if (!core) return;
    if (core->asksLicense() && !confirmed) {
        const auto text = downloads->catalog().licenseText(*core);
        if (text) {
            licenseLines_ = wrapLicense(*text);
            licenseTop_ = 0;
        } else {
            status_ = "THE CORE LICENSE FAILED VERIFICATION.";
        }
        return;
    }
    const auto directory = platform::pathFromUtf8(gui.settings().paths.cores);
    status_ = downloads->start(core->name, directory);
    licenseLines_.clear();
}

void CoresScreen::draw(Gui& gui, Painter& p) {
    auto* downloads = gui.host().coreDownloads();
    if (downloads) {
        if (auto message = downloads->takeMessage()) {
            status_ = std::move(*message);
            select(gui, selected_);
        }
    }
    if (!licenseLines_.empty()) {
        p.text(7, 17, license_, Ink::Heading, {.maxChars = kLineWidth});
        for (int i = 0; i < kLicenseRows; ++i) {
            const auto pos = static_cast<std::size_t>(i + licenseTop_);
            if (pos == licenseLines_.size()) break;
            p.text(7, 30 + i * 9, licenseLines_[pos], Ink::Label, {.maxChars = kLineWidth});
        }
        p.scrollBar(229, 27, licenseTop_, static_cast<int>(licenseLines_.size()), kLicenseRows,
                    128);
        p.button(140, 163, 186, 175, "BACK", false);
        p.button(191, 163, 236, 175, std::string_view(installed_ ? "UPDATE" : "INSTALL"), false);
        return;
    }

    const auto all = systems::all();
    p.sunkenBox(5, 17, 226, 113);
    p.scrollBar(229, 17, first_, static_cast<int>(all.size()) + 1, kCoreRows, 98);
    for (int row = 0; row < kCoreRows; ++row) {
        const auto i = static_cast<std::size_t>(row + first_);
        if (i > all.size()) break;
        const int y = 22 + 9 * row;
        if (static_cast<int>(i) == selected_) p.cursorBar(5, 226, y - 1, 8);
        const bool sgb = i == all.size();
        p.text(10, y, sgb ? "Super Game Boy" : all[i].name, Ink::Value, {.maxChars = 25});
        const auto tier = sgb ? systems::ReleaseTier::AddOn : all[i].releaseTier;
        p.text(163, y, systems::releaseTierName(tier), Ink::Label);
    }
    p.text(7, 122, found_, Ink::Heading, {.maxChars = 38});
    p.text(7, 132, version_, Ink::Label, {.maxChars = 38});
    p.text(7, 142, license_, Ink::Label, {.maxChars = 38});

    const bool busy = downloads && downloads->busy();
    if (busy || !name_.empty()) {
        p.button(191, 163, 236, 175,
                 std::string_view(busy         ? "CANCEL"
                                  : installed_ ? "UPDATE"
                                               : "INSTALL"),
                 false);
    }
    const auto message = busy ? std::string_view{"DOWNLOADING CORE..."} : std::string_view{status_};
    if (!message.empty()) {
        p.text(7, 178, message, Ink::Label, {.maxChars = 38});
    } else if (!downloads || downloads->catalog().empty()) {
        p.text(7, 178, "NO SIGNED CORE LIST IN THIS BUILD.");
    }
}

void CoresScreen::key(Gui& gui, GuiKey key, char, char) {
    if (!licenseLines_.empty()) {
        const int last = std::max(0, static_cast<int>(licenseLines_.size()) - kLicenseRows);
        if (key == GuiKey::Up) licenseTop_ = std::max(0, licenseTop_ - 1);
        if (key == GuiKey::Down) licenseTop_ = std::min(last, licenseTop_ + 1);
        if (key == GuiKey::PageUp) licenseTop_ = std::max(0, licenseTop_ - kLicenseRows);
        if (key == GuiKey::PageDown) licenseTop_ = std::min(last, licenseTop_ + kLicenseRows);
        if (key == GuiKey::Enter) action(gui, true);
        return;
    }
    switch (key) {
    case GuiKey::Up: select(gui, selected_ - 1); break;
    case GuiKey::Down: select(gui, selected_ + 1); break;
    case GuiKey::PageUp: select(gui, selected_ - kCoreRows); break;
    case GuiKey::PageDown: select(gui, selected_ + kCoreRows); break;
    case GuiKey::Enter: action(gui, false); break;
    default: break;
    }
}

void CoresScreen::click(Gui& gui, int x, int y) {
    using widgets::inArea;
    if (!licenseLines_.empty()) {
        const int last = std::max(0, static_cast<int>(licenseLines_.size()) - kLicenseRows);
        if (inArea(x, y, 229, 27, 236, 34)) licenseTop_ = std::max(0, licenseTop_ - 1);
        if (inArea(x, y, 229, 147, 236, 154)) licenseTop_ = std::min(last, licenseTop_ + 1);
        if (inArea(x, y, 229, 35, 236, 146)) licenseTop_ = (y - 35) * last / 111;
        if (inArea(x, y, 140, 163, 186, 175)) licenseLines_.clear();
        if (inArea(x, y, 191, 163, 236, 175)) action(gui, true);
        return;
    }
    if (inArea(x, y, 191, 163, 236, 175)) action(gui, false);
    if (inArea(x, y, 5, 20, 226, 109)) select(gui, first_ + (y - 20) / 9);
    if (inArea(x, y, 229, 17, 236, 25)) select(gui, selected_ - 1);
    if (inArea(x, y, 229, 106, 236, 115)) select(gui, selected_ + 1);
}

} // namespace retroz::gui
