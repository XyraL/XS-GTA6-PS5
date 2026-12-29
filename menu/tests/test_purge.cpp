#include "check.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"
#include "world/purge.hpp"

#include "ol/ol.hpp"

#include <string>

/* Purge night, on the Chaos & Zombies page. */

using namespace ol;

namespace {

using Street = FakeStreet;
using TimeSet = test::Recorded<natives::timeSet>;
using SetGroup = test::Recorded<natives::pedSetGroup>;
using IgnoredByPolice = test::Recorded<menu::natives::policeIgnore>;
using IgnoreCrimes = test::Recorded<menu::natives::crimesIgnore>;
using Alarm = test::Recorded<menu::natives::vehicleStartAlarm>;
using Attack = Street::Attack;

int32_t gameClock[3]; /* hour, minute and second */

Vec3 north(float metres) {
    return fake::playerPosition + Vec3{.y = metres};
}

void addPasserby(float metres) {
    constexpr uint32_t ofStreet = 1U << 18U;
    constexpr uint32_t outInWorld = 0x4;
    Street::addPerson(north(metres));
    Street::Entities::set(Street::next - 1, 0xe8, ofStreet | outInWorld);
}

void openChaos(int32_t hour, const char *settings = "") {
    test::start(settings);
    purge::isOn = false;
    gameClock[0] = hour;
    gameClock[1] = 0;
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    TimeSet::use();
    SetGroup::use();
    IgnoredByPolice::use();
    IgnoreCrimes::use();
    Alarm::use();
    test::Recorded<menu::natives::pedGroup>::use();
    test::put(
        natives::timeSet, +[](NativeContext *context) {
            TimeSet::count++;
            gameClock[0] = context->args[0].i;
            gameClock[1] = context->args[1].i;
        });
    test::put(addresses::clock, gameClock);
    test::putRest(needs<purgeNeeds, menu::natives::policeActive>);
    test::openMenu();
    CHECK(test::choose("World Menu"));
    CHECK(test::choose("Zombies & Purge"));
}

} // namespace

TEST(thePurgeLastsUntilTheMorning) {
    openChaos(14);
    addPasserby(10.0F);
    addPasserby(20.0F);
    Street::addParkedCar(north(40.0F));
    CHECK(test::choose("Purge night"));
    CHECK(test::game.help.find("The purge has begun") != std::string::npos);
    CHECK_EQUAL(gameClock[0], 22);
    CHECK_EQUAL(Alarm::count, 1);
    test::frames(40);
    CHECK_EQUAL(IgnoredByPolice::args[2].u, 1);
    CHECK_EQUAL(IgnoreCrimes::args[2].u, 1);
    CHECK_EQUAL(SetGroup::count, 2);
    CHECK_EQUAL(Attack::count, 2); /* the first the player, and the second the first */

    gameClock[0] = 5;
    gameClock[1] = 59;
    test::frames(200);
    CHECK(purge::isOn);
    gameClock[0] = 6;
    test::frames(2);
    CHECK(!purge::isOn);
    CHECK(test::game.help.find("The sun is up") != std::string::npos);
    test::frames(2);
    CHECK_EQUAL(SetGroup::count, 4); /* both are who they were */
    CHECK_EQUAL(IgnoredByPolice::args[2].u, 0);
}

TEST(aPurgeInTheNightKeepsTheTime) {
    openChaos(2);
    CHECK(test::choose("Purge night"));
    test::frames(5);
    CHECK_EQUAL(TimeSet::count, 0);
    CHECK_EQUAL(gameClock[0], 2);
    CHECK(test::choose("Purge night"));
    test::frames(2);
    CHECK(test::game.help.find("The purge is over") != std::string::npos);
}

TEST(theyOnlyFightEachOtherWhenThePlayerWantsIt) {
    openChaos(23, "purge_hunts_me=0\n");
    addPasserby(10.0F);
    addPasserby(20.0F);
    CHECK(test::choose("Purge night"));
    test::frames(40);
    CHECK_EQUAL(SetGroup::count, 2);
    CHECK_EQUAL(Attack::count, 1); /* the first has nobody to attack yet */
    CHECK_EQUAL(Attack::args[2].u, Street::person(0).handle().lo);
}

TEST(aClockThatDoesNotMoveEndsThePurge) {
    openChaos(14);
    test::put(natives::timeSet, +[](NativeContext * /*context*/) {}); /* the game does not take the time */
    CHECK(test::choose("Purge night"));
    test::frames(60);
    CHECK(purge::isOn);
    test::frames(70);
    CHECK(!purge::isOn);
}
