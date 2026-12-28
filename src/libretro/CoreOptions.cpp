#include "libretro/CoreOptions.h"

#include <algorithm>
#include <utility>

namespace retroz {
namespace {

std::string str(const char* s) { return s ? s : ""; }

std::string trim(std::string_view s) {
    const auto begin = s.find_first_not_of(' ');
    if (begin == std::string_view::npos) return {};
    const auto end = s.find_last_not_of(' ');
    return std::string(s.substr(begin, end - begin + 1));
}

template <typename Values>
std::vector<std::string> collectValues(const Values& values) {
    std::vector<std::string> out;
    for (const auto& v : values) {
        if (!v.value) break;
        out.emplace_back(v.value);
    }
    return out;
}

// Each value's label (empty where the core gave none), in the same order.
template <typename Values>
std::vector<std::string> collectLabels(const Values& values) {
    std::vector<std::string> out;
    for (const auto& v : values) {
        if (!v.value) break;
        out.emplace_back(str(v.label));
    }
    return out;
}

} // namespace

void CoreOptions::setFromVariables(const retro_variable* vars) {
    std::vector<Option> next;
    for (; vars && vars->key; ++vars) {
        // "Description; value1|value2|value3" -- the first value is the default.
        const std::string_view spec = vars->value ? vars->value : "";
        Option opt;
        opt.key = vars->key;
        const auto semicolon = spec.find(';');
        opt.description = trim(spec.substr(0, semicolon));
        if (semicolon != std::string_view::npos) {
            std::string_view rest = spec.substr(semicolon + 1);
            while (!rest.empty()) {
                const auto bar = rest.find('|');
                std::string value = trim(rest.substr(0, bar));
                if (!value.empty()) opt.values.push_back(std::move(value));
                if (bar == std::string_view::npos) break;
                rest = rest.substr(bar + 1);
            }
        }
        if (!opt.values.empty()) opt.defaultValue = opt.values.front();
        next.push_back(std::move(opt));
    }
    replace(std::move(next));
}

void CoreOptions::setFromDefinitions(const retro_core_option_definition* defs) {
    std::vector<Option> next;
    for (; defs && defs->key; ++defs) {
        Option opt;
        opt.key = defs->key;
        opt.description = str(defs->desc);
        opt.info = str(defs->info);
        opt.values = collectValues(defs->values);
        opt.labels = collectLabels(defs->values);
        opt.defaultValue = str(defs->default_value);
        next.push_back(std::move(opt));
    }
    replace(std::move(next));
}

void CoreOptions::setFromV2(const retro_core_options_v2& options) {
    std::vector<Category> categories;
    for (auto* cat = options.categories; cat && cat->key; ++cat) {
        categories.push_back({cat->key, str(cat->desc), str(cat->info)});
    }
    std::vector<Option> next;
    for (auto* def = options.definitions; def && def->key; ++def) {
        Option opt;
        opt.key = def->key;
        opt.description = str(def->desc);
        opt.info = str(def->info);
        opt.category = str(def->category_key);
        // Under its category's heading, the shorter name and help the core gives for that
        // ("CPU Core" rather than "Core > CPU Core").
        if (!opt.category.empty() && def->desc_categorized && *def->desc_categorized) {
            opt.description = def->desc_categorized;
        }
        if (!opt.category.empty() && def->info_categorized && *def->info_categorized) {
            opt.info = def->info_categorized;
        }
        opt.values = collectValues(def->values);
        opt.labels = collectLabels(def->values);
        opt.defaultValue = str(def->default_value);
        next.push_back(std::move(opt));
    }
    replace(std::move(next));
    categories_ = std::move(categories);
}

void CoreOptions::add(Option option) {
    if (find(option.key)) return;
    if (option.value.empty()) option.value = option.defaultValue;
    option.loadedValue = option.value;
    options_.insert(options_.begin(), std::move(option));
}

void CoreOptions::markLoaded() {
    for (auto& opt : options_) opt.loadedValue = opt.value;
}

void CoreOptions::replace(std::vector<Option> next) {
    for (auto& opt : next) {
        if (opt.defaultValue.empty() && !opt.values.empty()) opt.defaultValue = opt.values.front();
        opt.value = opt.loadedValue = opt.defaultValue;
        // Keep a value chosen earlier if the core still accepts it.
        if (const Option* old = find(opt.key)) {
            if (std::ranges::find(opt.values, old->value) != opt.values.end()) {
                opt.value = old->value;
            }
            opt.loadedValue = old->loadedValue;
        }
    }
    options_ = std::move(next);
    categories_.clear(); // setFromV2 sets them again
    updated_ = true;
}

std::string_view CoreOptions::Option::label(std::string_view of) const {
    for (std::size_t i = 0; i < values.size() && i < labels.size(); ++i) {
        if (values[i] == of && !labels[i].empty()) return labels[i];
    }
    return of;
}

const CoreOptions::Option* CoreOptions::find(std::string_view key) const {
    const auto it = std::ranges::find(options_, key, &Option::key);
    return it == options_.end() ? nullptr : &*it;
}

const char* CoreOptions::get(std::string_view key) const {
    const Option* opt = find(key);
    return opt ? opt->value.c_str() : nullptr;
}

bool CoreOptions::set(std::string_view key, std::string_view value) {
    const auto it = std::ranges::find(options_, key, &Option::key);
    if (it == options_.end()) return false;
    if (std::ranges::find(it->values, value) == it->values.end()) return false;
    if (it->value != value) {
        it->value = std::string(value);
        updated_ = true;
    }
    return true;
}

bool CoreOptions::consumeUpdated() { return std::exchange(updated_, false); }

} // namespace retroz
