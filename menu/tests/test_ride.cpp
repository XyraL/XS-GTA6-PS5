#include "check.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"
#include "self/self.hpp"

#include "animations/clip.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <map>
#include <string>

/* Ride animals in the Self Menu. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Attach = test::Recorded<menu::natives::entityAttach>;
using Detach = test::Recorded<menu::natives::entityDetach>;
using Do = test::Recorded<menu::natives::pedDo>;
using Swimming = test::Recorded<menu::natives::pedSwimming>;
using IsDown = test::Recorded<menu::natives::pedIsDown>;
using IgnoreEvents = test::Recorded<menu::natives::pedIgnoreEvents>;
using Freeze = test::Recorded<natives::entityFreeze>;
using Visible = test::Recorded<natives::entityVisible>;
using Collision = test::Recorded<menu::natives::entityCollision>;

constexpr uint64_t alligator = hashOf("crr_alligator_american_m_00");

Handle body; /* of the player now */
int32_t takenOffAfter; /* so many times that the menu put them on */
std::map<uint64_t, bool> mayFall; /* whom something can knock over, as far as the menu said */

void openRide(const char *settings = "") {
    test::start(settings);
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    body = fake::player;
    takenOffAfter = 0;
    Attach::use();
    Detach::use();
    Do::use();
    Swimming::use();
    mayFall.clear();
    test::put(
        menu::natives::pedCanRagdoll, +[](NativeContext *context) { mayFall[context->args[0].u] = context->args[2].u != 0; });
    IsDown::use();
    IgnoreEvents::use();
    Freeze::use();
    Visible::use();
    Collision::use();
    test::put(
        menu::natives::playerBecome, +[](NativeContext *context) {
            std::memcpy(&body.lo, &context->args[1], sizeof body.lo);
            std::memcpy(&body.hi, &context->args[2], sizeof body.hi);
            context->result[0].u = 1;
        });
    test::put(
        natives::playerHandle, +[](NativeContext *context) {
            context->result[0].u = body.lo;
            context->result[1].u = body.hi;
        });
    test::put(
        menu::natives::entityAttached, +[](NativeContext *context) { context->result[0].u = Attach::count > takenOffAfter ? 1 : 0; });
    test::put(
        natives::entityHeight, +[](NativeContext *context) {
            constexpr float height = 0.4F;
            std::memcpy(context->result, &height, sizeof height);
        });
    test::putRest(needs<menu::natives::playerBecome, natives::entityKeep, personNeeds, Entity::removeNeeds,
                        Entity::moveNeeds, Entity::invincibleNeeds, natives::pedStopTasks,
                        clipNeeds>);
    Street::setModel(alligator);
    test::openMenu();
    CHECK(test::choose("Self Menu"));
    CHECK(test::choose("Ride animals"));
}

void getOn() {
    CHECK(test::select("Animal"));
    test::press(buttons::cross);
    test::frames(10);
}

} // namespace

TEST(sitsOnTheAnimalThatThePlayerSteers) {
    openRide();
    getOn();
    CHECK_EQUAL(Street::next, 1);
    CHECK_EQUAL(body.lo, Street::person(0).handle().lo);
    CHECK_EQUAL(Attach::count, 1);
    CHECK_EQUAL(Attach::args[0].u, fake::player.lo);
    CHECK_EQUAL(Attach::args[2].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Attach::args[4].i, -1);
    const Vec3 saddle = Attach::argument<Vec3>(5);
    CHECK(saddle.z > 1.0F && saddle.z < 1.05F); /* the back is 2 cm higher than the middle of the animal */
    CHECK_EQUAL(Do::count, 1);
    CHECK_EQUAL(Do::args[0].u, fake::player.lo);
    CHECK_EQUAL(Do::args[2].u, textKeyOf("sit_ground"));

    CHECK(test::select("Higher or lower"));
    test::press(buttons::padRight);
    CHECK_EQUAL(Attach::count, 2);
    CHECK(Attach::argument<Vec3>(5).z > saddle.z);

    test::frames(60);
    CHECK_EQUAL(Attach::count, 2);
}

/* Being knocked over is how a rider falls off. */
TEST(nothingKnocksTheRiderOff) {
    openRide();
    getOn();
    CHECK(mayFall.contains(fake::player.lo) && !mayFall[fake::player.lo]);
    CHECK(mayFall.contains(Street::person(0).handle().lo) && !mayFall[Street::person(0).handle().lo]);

    const int32_t before = Attach::count;
    takenOffAfter = before; /* the game took them off */
    test::frame();
    CHECK_EQUAL(Attach::count, before + 1); /* back on at once */
    test::frames(31);
    CHECK_EQUAL(Do::count, 2); /* and sitting */

    IsDown::result = 1;
    test::frames(31);
    IsDown::result = 0;
    CHECK(Do::count >= 3);
    const int32_t poses = Do::count;
    test::frames(90);
    CHECK(Do::count <= poses + 1);
}

TEST(getsOffAndTheAnimalGoesAway) {
    openRide();
    CHECK(test::choose("Get off"));
    CHECK(test::game.help.find("not riding") != std::string::npos);
    getOn();
    CHECK(test::choose("Get off"));
    CHECK_EQUAL(body.lo, fake::player.lo);
    CHECK_EQUAL(Detach::count, 1);
    CHECK_EQUAL(Detach::args[0].u, fake::player.lo);
    CHECK(mayFall[fake::player.lo]);
    /* An alligator does not wait for the moment in which it goes away. */
    CHECK_EQUAL(IgnoreEvents::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(IgnoreEvents::args[2].u, 1);
    CHECK_EQUAL(Freeze::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Freeze::args[2].u, 1);
    CHECK_EQUAL(Visible::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Visible::args[2].u, 0);
    CHECK_EQUAL(Collision::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Collision::args[2].u, 0);
    test::frames(40);
    CHECK(Street::isGone(Street::person(0)));
    CHECK(!isPlayingAsAnimal());

    getOn(); /* and once more */
    CHECK_EQUAL(body.lo, Street::person(1).handle().lo);
}

TEST(endsWhenThePlayerReturnsOnAnotherPage) {
    openRide();
    getOn();
    endPlayingAsAnimal();
    test::frames(2);
    CHECK_EQUAL(body.lo, fake::player.lo);
    CHECK_EQUAL(Detach::count, 1);
    CHECK(test::choose("Get off"));
    CHECK(test::game.help.find("not riding") != std::string::npos);
}

TEST(aSharkNeedsWater) {
    openRide("ride_animal=13\n");
    Street::setModel(hashOf("crf_shark_tiger_m_00"));
    getOn();
    CHECK_EQUAL(Street::next, 0);
    CHECK(test::game.help.find("Swim out") != std::string::npos);
    Swimming::result = 1;
    getOn();
    CHECK_EQUAL(Street::next, 1);
    CHECK_EQUAL(Attach::count, 1);
    CHECK_EQUAL(Do::args[2].u, textKeyOf("sit_ledge"));
}
