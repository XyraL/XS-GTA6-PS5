#include "check.hpp"
#include "misc/misc.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

/* Skipping cutscenes. */

using namespace ol;

namespace {

using Hold = test::Recorded<menu::natives::buttonHold>;
using GameCamera = test::Recorded<menu::natives::gameCameraShown>;
using Control = test::Recorded<menu::natives::playerHasControl>;

void start() {
    test::start();
    Hold::use();
    GameCamera::use();
    Control::use();
    GameCamera::result = 1;
    Control::result = 1;
    test::openMenu();
    CHECK(test::choose("World Menu"));
    CHECK(test::choose("Missions Menu"));
    CHECK(test::choose("Skip cutscenes"));
    CHECK(skipsScenes);
}

/* A second in the game and on the clock. */
void seconds(int32_t count) {
    constexpr int32_t framesInOne = 30;
    for (int32_t i = 0; i < count * framesInOne; i++) {
        test::game.clock += 1'000'000 / framesInOne;
        test::frame();
    }
}

} // namespace

TEST(holdsTheSkipButtonInACutscene) {
    start();
    seconds(3);
    CHECK_EQUAL(Hold::count, 0);
    GameCamera::result = 0;
    Control::result = 0;
    seconds(2);
    CHECK(Hold::count > 20);
    CHECK_EQUAL(Hold::args[1].u, 0xcdc4e4e9U);
    seconds(15);
    const int32_t held = Hold::count;
    seconds(5);
    CHECK_EQUAL(Hold::count, held); /* it gives up on this one */
    GameCamera::result = 1;
    Control::result = 1;
    seconds(1);
    GameCamera::result = 0;
    Control::result = 0;
    seconds(2);
    CHECK(Hold::count > held); /* but not on the next one */
}

TEST(leavesTheCamerasOfTheMenuAlone) {
    start();
    GameCamera::result = 0; /* the player still has control */
    seconds(5);
    CHECK_EQUAL(Hold::count, 0);
}
