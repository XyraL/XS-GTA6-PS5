#include "check.hpp"
#include "fake_marks.hpp"
#include "fake_street.hpp"
#include "misc/drone.hpp"
#include "recorded.hpp"
#include "xyral/powers.hpp"

#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <map>

/* Rewind, Stop time and Portals. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Hold = test::Recorded<menu::natives::entityHold>;
using SetVelocity = test::Recorded<natives::entitySetVelocity>;
using SetHealth = test::Recorded<natives::entitySetHealth>;
using Heading = test::Recorded<menu::natives::entitySetHeading>;
using IgnoreEvents = test::Recorded<menu::natives::pedIgnoreEvents>;
using Wander = test::Recorded<menu::natives::pedWander>;

Vec3 where; /* the player */

void answerPosition(NativeContext *context) {
    std::memcpy(context->result, &where, sizeof where);
}

void setPosition(NativeContext *context) {
    std::memcpy(&where, &context->args[2], 3 * sizeof(float));
}

void answerVelocity(NativeContext *context) {
    constexpr Vec3 velocity = {.x = 7.0F};
    std::memcpy(context->result, &velocity, sizeof velocity);
}

void openPowers() {
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Powers"));
}

void startAlone(const char *settings) {
    test::start(settings);
    drone::isOn = false;
    where = fake::playerPosition;
    SetVelocity::use();
    SetHealth::use();
    Heading::use();
    test::put(natives::entityPosition, answerPosition);
    test::put(natives::entityMove, setPosition);
    test::put(natives::entityVelocity, answerVelocity);
    test::Recorded<natives::entityHealth>::use();
    test::Recorded<natives::entityHealth>::result = 150;
    test::putRest(needs<rewindNeeds, screenBoxNeeds, cameraRayNeeds>);
    openPowers();
}

} // namespace

/* --- Rewind ------------------------------------------------------------------------------------ */

TEST(rewindGoesBackTheWayThePlayerCame) {
    constexpr uint32_t both = buttons::l3 | buttons::r3;
    startAlone("rewind_speed=1\n");
    CHECK(test::choose("Rewind"));
    test::press(test::openCombo);
    const float first = where.x;
    for (int32_t i = 0; i < 60; i++) {
        where.x += 0.5F;
        test::frame();
    }
    const float last = where.x;
    test::Recorded<natives::entityHealth>::result = 90; /* they got hurt on the way */
    for (int32_t i = 0; i < 20; i++) {
        test::frame(both);
    }
    CHECK(where.x < last - 5.0F);
    CHECK(where.x > first);
    CHECK_EQUAL(SetHealth::args[2].u, 150);
    CHECK_EQUAL(SetVelocity::argument<Vec3>(2).x, 7.0F);
    for (int32_t i = 0; i < 100; i++) {
        test::frame(both);
    }
    CHECK(where.x < first + 1.0F); /* no further than the start */
    const float now = where.x;
    test::frames(5);
    CHECK_EQUAL(where.x, now);
}

TEST(rewindDoesNotCrossATeleport) {
    constexpr uint32_t both = buttons::l3 | buttons::r3;
    startAlone("rewind_speed=1\n");
    CHECK(test::choose("Rewind"));
    test::press(test::openCombo);
    test::frames(30);
    where.x += 500.0F;
    test::frames(5);
    for (int32_t i = 0; i < 60; i++) {
        test::frame(both);
    }
    CHECK(where.x > 500.0F);
}

/* --- Stop time --------------------------------------------------------------------------------- */

TEST(timeStopsForOthersAndGoesOn) {
    test::start();
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    Hold::use();
    SetVelocity::use();
    IgnoreEvents::use();
    Wander::use();
    test::put(natives::entityVelocity, answerVelocity);
    test::putRest(needs<stopTimeNeeds, nearbyNeeds>);
    const Vehicle car = Street::addCar();
    const Person person = Street::addPerson();
    openPowers();
    CHECK(test::choose("Stop time"));
    test::frames(12);
    CHECK(Hold::count >= 2);
    CHECK_EQUAL(Hold::args[2].u, 1);
    CHECK_EQUAL(SetVelocity::argument<Vec3>(2).length(), 0.0F);
    CHECK_EQUAL(IgnoreEvents::args[0].u, person.handle().lo);
    CHECK_EQUAL(IgnoreEvents::args[2].u, 1);
    Hold::use();
    SetVelocity::use();
    CHECK(test::choose("Stop time"));
    test::frames(2);
    CHECK(Hold::count >= 2);
    CHECK_EQUAL(Hold::args[2].u, 0);
    CHECK_EQUAL(SetVelocity::args[0].u, car.handle().lo);
    CHECK_EQUAL(SetVelocity::argument<Vec3>(2).x, 7.0F); /* it drives on as fast as before */
    CHECK_EQUAL(IgnoreEvents::args[2].u, 0);
    Hold::use();
    test::frames(20);
    CHECK_EQUAL(Hold::count, 0);
}

/* --- Portals ----------------------------------------------------------------------------------- */

TEST(portalsLeadToEachOther) {
    constexpr float apart = 60.0F; /* metres */
    startAlone("");
    test::putRest(needs<mapMarkNeeds>);
    portals::removeBoth();
    portals::putHere(); /* four metres in front of the player */
    where.x += apart;
    portals::putHere();
    test::frames(60);
    CHECK_EQUAL(where.x, fake::playerPosition.x + apart);
    where.y += 4.0F - 1.0F; /* into the ring of the second one */
    test::frames(3);
    CHECK(where.x < fake::playerPosition.x + 1.0F);
    CHECK(Heading::count >= 1);

    /* Out of it, and not straight back in. */
    const Vec3 out = where;
    test::frames(60);
    CHECK_EQUAL(where.distance(out), 0.0F);

    portals::removeBoth();
    where.y = fake::playerPosition.y + 3.0F;
    const Vec3 stays = where;
    test::frames(60);
    CHECK_EQUAL(where.distance(stays), 0.0F);
}
