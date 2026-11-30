// A small INI reader and writer for retroz.cfg.
//
//   ; comment            # comment too
//   [section]
//   key = value
//
// Section and key names are case-insensitive and stored lowercase. Values are kept verbatim,
// minus surrounding whitespace. Order is preserved, so a file written back keeps its layout.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::config {

class Ini {
public:
    struct Entry {
        std::string key;
        std::string value;
    };
    struct Section {
        std::string name;
        std::vector<Entry> entries;
    };

    // Parses `text`. Lines that are neither a section header, a comment nor `key = value`
    // are skipped, each adding a message to `warnings` (with its line number).
    static Ini parse(std::string_view text, std::vector<std::string>* warnings = nullptr);

    // Serializes with `header` (each line prefixed "; ") at the top.
    std::string serialize(std::string_view header = {}) const;

    std::optional<std::string_view> get(std::string_view section, std::string_view key) const;
    void set(std::string_view section, std::string_view key, std::string_view value);

    const std::vector<Section>& sections() const { return sections_; }
    const Section* section(std::string_view name) const;

    // Copies every entry of `other` over this one (later layers win).
    void merge(const Ini& other);

private:
    Section& sectionFor(std::string_view name);
    std::vector<Section> sections_;
};

} // namespace retroz::config
