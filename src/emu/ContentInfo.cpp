#include "emu/ContentInfo.h"

#include "platform/Platform.h"

#include <algorithm>

namespace retroz::emu {

std::vector<ContentOverride> copyContentOverrides(const retro_system_content_info_override* list) {
    std::vector<ContentOverride> out;
    for (; list && list->extensions; ++list) {
        out.push_back({splitExtensions(list->extensions), list->need_fullpath});
    }
    return out;
}

std::optional<bool> overriddenFullpath(const std::vector<ContentOverride>& overrides,
                                       std::string_view extension) {
    for (const auto& o : overrides) {
        if (std::ranges::find(o.extensions, extension) != o.extensions.end()) return o.needFullpath;
    }
    return std::nullopt;
}

void GameInfoExt::assign(const std::vector<const Content*>& contents) {
    clear();
    texts_.resize(contents.size()); // before taking pointers into it
    infos_.resize(contents.size());
    for (std::size_t i = 0; i < contents.size(); ++i) {
        const Content& c = *contents[i];
        if (c.sourcePath.empty()) continue;
        auto& text = texts_[i];
        auto& info = infos_[i];
        // A game extracted (or patched) to a temporary file is an ordinary file to the core.
        const bool staged = !c.tempDirectory.empty();
        const bool inArchive = c.fromArchive() && !staged;
        const auto& file = staged ? c.corePath : c.sourcePath;
        text[Dir] = platform::pathToUtf8(file.parent_path());
        text[Name] = platform::pathToUtf8(file.stem());
        text[Ext] = c.extension;
        if (inArchive) {
            text[ArchivePath] = platform::pathToUtf8(file);
            text[ArchiveFile] = c.entryName;
            info.archive_path = text[ArchivePath].c_str();
            info.archive_file = text[ArchiveFile].c_str();
        } else {
            text[FullPath] = platform::pathToUtf8(file);
            info.full_path = text[FullPath].c_str();
        }
        info.dir = text[Dir].c_str();
        info.name = text[Name].c_str();
        info.ext = text[Ext].c_str();
        info.meta = "";
        info.data = c.data.empty() ? nullptr : c.data.data();
        info.size = c.data.size();
        info.file_in_archive = inArchive;
        // The Session keeps every game's bytes until the core is gone, asked or not.
        info.persistent_data = info.data != nullptr;
    }
}

void GameInfoExt::clear() {
    infos_.clear();
    texts_.clear();
}

} // namespace retroz::emu
