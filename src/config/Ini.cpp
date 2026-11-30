#include "config/Ini.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace retroz::config {
namespace {

std::string_view trim(std::string_view s) {
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return s;
}

std::string lower(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

Ini Ini::parse(std::string_view text, std::vector<std::string>* warnings) {
    Ini ini;
    std::string current;
    int lineNumber = 0;
    // A UTF-8 byte order mark, as some Windows editors add.
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    while (!text.empty()) {
        const std::size_t eol = text.find('\n');
        std::string_view line = text.substr(0, eol);
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
        ++lineNumber;

        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.back() != ']') {
                if (warnings) {
                    warnings->push_back(
                        std::format("line {}: section header without ']'", lineNumber));
                }
                continue;
            }
            current = lower(trim(line.substr(1, line.size() - 2)));
            ini.sectionFor(current);
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos || trim(line.substr(0, eq)).empty()) {
            if (warnings)
                warnings->push_back(std::format("line {}: not 'key = value'", lineNumber));
            continue;
        }
        ini.set(current, lower(trim(line.substr(0, eq))), trim(line.substr(eq + 1)));
    }
    return ini;
}

std::string Ini::serialize(std::string_view header) const {
    std::string out;
    while (!header.empty()) {
        const std::size_t eol = header.find('\n');
        out += "; ";
        out += header.substr(0, eol);
        out += '\n';
        header = eol == std::string_view::npos ? std::string_view{} : header.substr(eol + 1);
    }
    for (const Section& s : sections_) {
        if (!out.empty()) out += '\n';
        if (!s.name.empty()) out += std::format("[{}]\n", s.name);
        for (const Entry& e : s.entries) out += std::format("{} = {}\n", e.key, e.value);
    }
    return out;
}

const Ini::Section* Ini::section(std::string_view name) const {
    const std::string key = lower(name);
    const auto it = std::ranges::find(sections_, key, &Section::name);
    return it == sections_.end() ? nullptr : &*it;
}

std::optional<std::string_view> Ini::get(std::string_view section, std::string_view key) const {
    const Section* s = this->section(section);
    if (!s) return std::nullopt;
    const std::string k = lower(key);
    const auto it = std::ranges::find(s->entries, k, &Entry::key);
    if (it == s->entries.end()) return std::nullopt;
    return it->value;
}

Ini::Section& Ini::sectionFor(std::string_view name) {
    const std::string key = lower(name);
    const auto it = std::ranges::find(sections_, key, &Section::name);
    if (it != sections_.end()) return *it;
    return sections_.emplace_back(Section{key, {}});
}

void Ini::set(std::string_view section, std::string_view key, std::string_view value) {
    Section& s = sectionFor(section);
    const std::string k = lower(key);
    const auto it = std::ranges::find(s.entries, k, &Entry::key);
    if (it != s.entries.end()) {
        it->value = value;
    } else {
        s.entries.push_back({k, std::string(value)});
    }
}

void Ini::merge(const Ini& other) {
    for (const Section& s : other.sections_) {
        sectionFor(s.name); // keep empty sections too
        for (const Entry& e : s.entries) set(s.name, e.key, e.value);
    }
}

} // namespace retroz::config
