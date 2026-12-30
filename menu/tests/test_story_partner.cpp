#include "check.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"
#include "self/story_partner.hpp"

/* Jason or Lucia, whom the game brings along while the player is somebody else. */

using namespace ol;

namespace {

using Street = FakeStreet;
using SendAway = test::Recorded<menu::natives::storyCharacterSendAway>;
using Allow = test::Recorded<menu::natives::storyCharacterAllow>;

constexpr Handle lucia = {.lo = 0, .hi = 7}; /* a number may be 0 */
constexpr Handle jason = {.lo = 3, .hi = 7};
Handle ofLucia; /* her body, or empty */

void answer(NativeContext *context, const Handle &handle) {
    context->result[0].u = handle.lo;
    context->result[1].u = handle.hi;
}

StoryPartner partner;

void start() {
    test::start();
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    ofLucia = {};
    partner = {};
    SendAway::use();
    Allow::use();
    test::put(
        menu::natives::storyCharacterFind, +[](NativeContext *context) {
            constexpr uint32_t luciasName = 0xd058819f;
            answer(context, static_cast<uint32_t>(context->args[0].u) == luciasName ? lucia : jason);
        });
    test::put(
        menu::natives::storyCharacterOf,
        +[](NativeContext *context) { answer(context, context->args[0].u == fake::player.lo ? jason : Handle{}); });
    test::put(
        menu::natives::storyCharacterPerson, +[](NativeContext *context) {
            const bool isLucia = context->args[0].u == lucia.lo && context->args[1].u == lucia.hi;
            answer(context, isLucia ? ofLucia : fake::player);
        });
    test::frame();
}

void wait(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame();
        partner.update();
    }
}

} // namespace

TEST(aPartnerWhoCameAlongIsSentAway) {
    start();
    partner.leave(Player::current());
    ofLucia = Street::addPerson().handle();
    wait(60);
    CHECK_EQUAL(SendAway::count, 0); /* not while the player is somebody else */
    partner.comeBack();
    wait(20);
    CHECK_EQUAL(SendAway::count, 1);
    CHECK_EQUAL(SendAway::args[0].u, lucia.lo);
    CHECK_EQUAL(SendAway::args[1].u, lucia.hi);
    CHECK_EQUAL(Allow::count, 0);
    wait(200);
    CHECK_EQUAL(SendAway::count, 1);
    CHECK_EQUAL(Allow::count, 1); /* missions need her */
    CHECK_EQUAL(Allow::args[1].u, lucia.hi);
}

TEST(aPartnerWhoWasThereBeforeStays) {
    start();
    ofLucia = Street::addPerson().handle();
    partner.leave(Player::current());
    partner.comeBack();
    wait(200);
    CHECK_EQUAL(SendAway::count, 0);
    CHECK_EQUAL(Allow::count, 0);
}

TEST(aPartnerWhoComesLaterStays) {
    start();
    partner.leave(Player::current());
    partner.comeBack();
    wait(200);
    ofLucia = Street::addPerson().handle();
    wait(200);
    CHECK_EQUAL(SendAway::count, 0);
}
