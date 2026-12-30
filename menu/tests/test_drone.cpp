#include "check.hpp"
#include "fake_natives.hpp"
#include "misc/drone.hpp"
#include "misc/misc.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstring>

/* The FPV and attack drone. */

using namespace ol;

namespace {

using Place = test::Recorded<menu::natives::cameraSetPosition>;
using Render = test::Recorded<menu::natives::cameraRender>;
using Explosion = test::Recorded<natives::explosion>;
using Freeze = test::Recorded<natives::entityFreeze>;

bool isBlocked; /* whether every ray hits something */

void start(const char *settings) {
    test::start(settings);
    isBlocked = false;
    drone::isOn = false; /* the last test may have left it in the air */
    Place::use();
    Render::use();
    Explosion::use();
    Freeze::use();
    test::put(natives::rayStart, +[](NativeContext *context) { context->result[0].u = 1; });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            const int32_t hit = isBlocked ? 1 : 0;
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            context->result[0].u = 2;
        });
    test::putRest(needs<cameraNeeds, menu::natives::cameraSetRotation, natives::sceneFocus, natives::focusClear,
                        Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("FPV & attack drone"));
    CHECK(test::choose("Fly the drone"));
    CHECK(drone::isOn);
    test::press(test::openCombo); /* it hovers while the menu is open */
    test::frames(2);
}

void hold(uint32_t buttons, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::frame(buttons);
    }
}

Vec3 place() {
    return Place::argument<Vec3>(1);
}

} // namespace

TEST(theDroneFliesAndComesHome) {
    start("");
    const Vec3 first = place();
    CHECK(first.z > fake::playerPosition.z);
    CHECK_EQUAL(Freeze::args[2].u, 1); /* the player waits */
    hold(buttons::r1, 40);
    CHECK(place().z > first.z + 1.0F);
    const float high = place().z;
    hold(buttons::l1, 80);
    CHECK(place().z < high);
    test::press(buttons::circle);
    CHECK(!drone::isOn);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(Render::args[0].u, 0); /* the game's own camera is back */
    CHECK_EQUAL(Explosion::count, 0);
}

TEST(theDroneHidesItsButtonsFromTheGame) {
    start("");
    CHECK((test::frame(buttons::r2) & buttons::r2) != 0);
    CHECK((test::frame(buttons::square | buttons::r1) & buttons::r1) != 0);
    CHECK(!drone::isOn); /* Square goes to where it is */
    test::frames(3);
    CHECK((test::frame(buttons::r2) & buttons::r2) == 0);
}

TEST(aRacingDroneFallsWithoutThrottle) {
    start("drone_controls=1\n");
    const Vec3 first = place();
    test::frames(60);
    CHECK(place().z > first.z - 0.5F); /* the stick in the middle carries it */
    for (int32_t i = 0; i < 60; i++) {
        test::frame(0, {.x = 0, .y = -120}); /* the right stick leans it forward */
    }
    CHECK(place().distance(first) > 1.0F);
}

TEST(theAttackDroneExplodesWhereItHits) {
    start("drone_explodes=1\n");
    hold(buttons::r1, 10);
    CHECK_EQUAL(Explosion::count, 0);
    isBlocked = true;
    hold(buttons::r1, 3);
    CHECK_EQUAL(Explosion::count, 1);
    CHECK(!drone::isOn);
}

TEST(aNormalDroneBouncesOff) {
    start("");
    isBlocked = true;
    hold(buttons::r1, 20);
    CHECK_EQUAL(Explosion::count, 0);
    CHECK(drone::isOn);
}

TEST(theDroneDropsBombs) {
    start("drone_bombs=1\ndrone_load=1\n");
    test::frame(buttons::r2);
    test::frames(10);
    CHECK_EQUAL(Explosion::count, 0); /* it still falls */
    isBlocked = true;
    test::frames(2);
    CHECK_EQUAL(Explosion::count, 1);
    CHECK(drone::isOn);
}

TEST(theDroneAndTheFreeCamAreNotOnTogether) {
    start("");
    test::openMenu();
    CHECK(test::choose("Fly the drone"));
    CHECK(!drone::isOn);
    CHECK(test::choose("Fly the drone"));
    test::press(buttons::circle); /* back to the first page */
    test::press(buttons::circle);
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Camera"));
    CHECK(test::choose("Free cam (Square: land there)"));
    CHECK(!drone::isOn);
    CHECK(test::choose("Free cam (Square: land there)")); /* off again for the next test */
}
