#pragma once

#include <libretro.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz {

// The core's settings ("core options"), as declared through SET_VARIABLES or
// SET_CORE_OPTIONS(_INTL/_V2/_V2_INTL). Values are stored as strings, as in libretro.
class CoreOptions {
public:
    struct Option {
        std::string key;
        std::string description;
        std::string info;
        std::string category;
        std::vector<std::string> values;
        std::string defaultValue;
        std::string value; // current
    };

    // Each set*() replaces all previously declared options; values the user had already chosen
    // for keys that still exist (and are still valid) are kept.
    void setFromVariables(const retro_variable* vars);                 // v0, NULL-key terminated
    void setFromDefinitions(const retro_core_option_definition* defs); // v1
    void setFromV2(const retro_core_options_v2& options);              // v2

    // For GET_VARIABLE. The returned pointer stays valid until the options are redeclared.
    const char* get(std::string_view key) const;

    // Sets a value (from the user or SET_VARIABLE). Rejects values the core did not declare.
    bool set(std::string_view key, std::string_view value);

    // True once after any value changed (GET_VARIABLE_UPDATE semantics).
    bool consumeUpdated();

    const std::vector<Option>& all() const { return options_; }
    const Option* find(std::string_view key) const;

private:
    void replace(std::vector<Option> next);

    std::vector<Option> options_;
    bool updated_ = false;
};

} // namespace retroz
