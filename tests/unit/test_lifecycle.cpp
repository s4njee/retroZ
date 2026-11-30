#include "app/Lifecycle.h"

#include <doctest.h>

#include <array>
#include <utility>

using retroz::AppState;
using retroz::Lifecycle;

TEST_CASE("every valid transition is allowed") {
    const std::array<std::pair<AppState, AppState>, 12> valid{{
        {AppState::NoGameGUI, AppState::Loading},
        {AppState::NoGameGUI, AppState::Shutdown},
        {AppState::Loading, AppState::Running},
        {AppState::Loading, AppState::NoGameGUI},
        {AppState::Loading, AppState::Shutdown},
        {AppState::Running, AppState::PausedGUI},
        {AppState::Running, AppState::Loading},
        {AppState::Running, AppState::Shutdown},
        {AppState::PausedGUI, AppState::Running},
        {AppState::PausedGUI, AppState::Loading},
        {AppState::PausedGUI, AppState::Shutdown},
        {AppState::NoGameGUI, AppState::Shutdown},
    }};
    for (const auto& [from, to] : valid) {
        CAPTURE(retroz::appStateName(from));
        CAPTURE(retroz::appStateName(to));
        CHECK(Lifecycle::allowed(from, to));
    }
}

TEST_CASE("invalid transitions are rejected") {
    CHECK_FALSE(Lifecycle::allowed(AppState::NoGameGUI, AppState::Running));   // no game
    CHECK_FALSE(Lifecycle::allowed(AppState::NoGameGUI, AppState::PausedGUI)); // no game
    CHECK_FALSE(Lifecycle::allowed(AppState::Running, AppState::NoGameGUI));
    CHECK_FALSE(Lifecycle::allowed(AppState::PausedGUI, AppState::NoGameGUI));
    CHECK_FALSE(Lifecycle::allowed(AppState::Loading, AppState::PausedGUI));
    CHECK_FALSE(Lifecycle::allowed(AppState::Shutdown, AppState::Running));
    CHECK_FALSE(Lifecycle::allowed(AppState::Shutdown, AppState::Shutdown));
    CHECK_FALSE(Lifecycle::allowed(AppState::Running, AppState::Running));
}

TEST_CASE("transition changes state only when allowed") {
    Lifecycle life;
    CHECK(life.state() == AppState::NoGameGUI);
    CHECK(life.guiVisible());
    CHECK_FALSE(life.transition(AppState::Running, "test"));
    CHECK(life.state() == AppState::NoGameGUI);
    CHECK(life.transition(AppState::Loading, "test"));
    CHECK(life.transition(AppState::Running, "test"));
    CHECK_FALSE(life.guiVisible());
    CHECK(life.transition(AppState::PausedGUI, "test"));
    CHECK(life.guiVisible());
    CHECK(life.transition(AppState::Shutdown, "test"));
    CHECK_FALSE(life.transition(AppState::Running, "test"));
}
