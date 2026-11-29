#include "app/Pacing.h"
#include "audio/RateControl.h"

#include <doctest.h>

using retroz::audio::RateControl;

TEST_CASE("rate control is neutral at the target") {
    CHECK(RateControl{}.ratio(0.064, 0.064) == doctest::Approx(1.0));
}

TEST_CASE("a fuller queue plays faster, an emptier one slower") {
    const RateControl rc;
    CHECK(rc.ratio(0.096, 0.064) > 1.0);
    CHECK(rc.ratio(0.032, 0.064) < 1.0);
    CHECK(rc.ratio(0.096, 0.064) == doctest::Approx(1.0025));
}

TEST_CASE("rate control never exceeds its maximum deviation") {
    const RateControl rc;
    CHECK(rc.ratio(10.0, 0.064) == doctest::Approx(1.005));
    CHECK(rc.ratio(0.0, 0.064) == doctest::Approx(0.995));
    CHECK(rc.ratio(0.05, 0.0) == doctest::Approx(1.0));
}

TEST_CASE("VSync pacing only when the display is within 1% of the core rate") {
    CHECK(retroz::shouldSyncToVsync(60.0, 60.0988));  // SNES on a 60 Hz display
    CHECK(retroz::shouldSyncToVsync(59.94, 60.0988)); // NTSC-ish display
    CHECK_FALSE(retroz::shouldSyncToVsync(144.0, 60.0988));
    CHECK_FALSE(retroz::shouldSyncToVsync(50.0, 60.0988));
    CHECK_FALSE(retroz::shouldSyncToVsync(0.0, 60.0)); // unknown refresh rate
}
