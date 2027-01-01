#include "check.hpp"
#include "fake_keyboard.hpp"
#include "fake_lan.hpp"

#include "online/cars.hpp"
#include "online/puppet.hpp"
#include "online/rules.hpp"
#include "online/voice.hpp"
#include "self/self.hpp"
#include "settings/settings.hpp"
#include "world/density.hpp"

#include <cmath>

/* What a host sets for everybody, the admins, and talking. Who hears whom is tested with the library and the loader. */

using namespace ol;

namespace {

using Lan = FakeLan;
using Act = OnlineBox::Act;
using Street = FakeStreet;
using online::Device;

constexpr Vec3 here = fake::playerPosition;

void start(const char *settings = nullptr) {
    test::start(settings);
    Lan::use();
    test::putRest(needs<lan::puppetNeeds, lan::carNeeds, Inventory::weaponNeeds, Vehicle::seatNeeds>);
}

void open(const char *page) {
    test::openMenu();
    CHECK(test::choose("LINK"));
    CHECK(test::choose(page));
}

bool isClose(float value, float wanted) {
    return std::fabs(value - wanted) < 0.1F;
}

/* As after the host has said so. */
void rule(xl_rule number, int32_t value) {
    Lan::status.rules[number] = static_cast<uint16_t>(value);
    Lan::frames(2);
}

/* Right or left on a row, and what it sends. */
std::vector<OnlineBox::Order> change(const char *label, uint32_t button = buttons::padRight) {
    Lan::take(Act::Command);
    CHECK(test::select(label));
    Lan::frame(button);
    Lan::frame();
    return Lan::take(Act::Command);
}

bool isRule(const OnlineBox::Order &order, xl_rule number, uint32_t value) {
    return order.number == XL_COMMAND_RULE && order.player == number && order.other == value;
}

void tellOrder(xl_order order, uint32_t other = 0, const char *text = "", const xl_vector &place = {}) {
    xl_event event = {.kind = XL_EVENT_ORDER, .player = 0, .number = static_cast<uint32_t>(order)};
    event.other = other;
    event.place = place;
    std::strcpy(event.text, text);
    Lan::tell(event);
    Lan::frames(2);
}

std::string savedSettings() {
    if (isMenuOpen()) {
        test::press(test::openCombo);
    }
    Lan::frames(310);
    return test::game.saved;
}

} // namespace

/* --- The page --- */

/* The menu has the ranges once more, as the library is not in the game. */
TEST(theMenuKnowsEachRuleAsTheHostDoes) {
    for (const bool isHigh : {false, true}) {
        std::string settings;
        for (int i = 0; i < XL_RULES; i++) {
            settings += std::string("rule_") + xl_rule_about(i)->key + (isHigh ? "=99999\n" : "=-99999\n");
        }
        start(settings.c_str());
        Lan::join(true);
        Lan::frames(2);
        bool isSent[XL_RULES] = {};
        for (const OnlineBox::Order &order : Lan::take(Act::Command)) {
            CHECK_EQUAL(order.number, static_cast<uint32_t>(XL_COMMAND_RULE));
            const xl_rule_info &about = *xl_rule_about(order.player);
            CHECK_EQUAL(order.other, uint32_t{isHigh ? about.most : about.least});
            isSent[order.player] = true;
        }
        for (int i = 0; i < XL_RULES; i++) {
            const xl_rule_info &about = *xl_rule_about(i);
            CHECK_EQUAL(isSent[i], (isHigh ? about.most : about.least) != about.normal);
        }
    }
}

TEST(nothingIsSentWhileAllIsAsUsual) {
    start();
    Lan::join(true);
    Lan::frames(3);
    CHECK(Lan::take(Act::Command).empty());
    CHECK(Lan::take(Act::Admins).empty());
}

TEST(setsUpAGameBeforeItIsThere) {
    start();
    Lan::frames(2);
    open("Server settings");
    CHECK(test::shows("set up your own game"));
    CHECK(change("No guns", buttons::cross).empty());
    change("Everybody jumps (0 = usual)");
    change("Everybody runs");
    Lan::frames(60);
    CHECK(test::shows("x2"));
    const std::string saved = savedSettings();
    CHECK(saved.find("rule_guns=1") != std::string::npos);
    CHECK(saved.find("rule_jump=1") != std::string::npos);
    CHECK(saved.find("rule_run=2") != std::string::npos);
    Lan::join(true);
    Lan::frames(2);
    CHECK_EQUAL(Lan::take(Act::Command).size(), 3U);
}

TEST(playersCanOnlyLook) {
    start();
    Lan::join();
    Lan::status.rules[XL_RULE_LIMIT] = 90;
    Lan::frames(2);
    open("Server settings");
    Lan::frames(3);
    CHECK(test::shows("only look"));
    CHECK(test::select("Speed limit, km/h (0 = none)"));
    CHECK(test::shows(">90<"));
    CHECK(change("No guns", buttons::cross).empty());
    CHECK(change("Everybody runs").empty());
    CHECK(change("Players can hurt each other", buttons::cross).empty());
    CHECK(change("Everything as usual", buttons::cross).empty());
    Lan::frames(3);
    CHECK(!test::shows("x2"));
    CHECK(savedSettings().find("rule_guns=1") == std::string::npos);
}

TEST(adminsChangeTheGameAndNotTheirOwn) {
    start();
    Lan::join();
    Lan::status.level = XL_ADMIN;
    Lan::frames(2);
    open("Server settings");
    Lan::frame();
    CHECK(test::shows("change all of it"));
    auto sent = change("No guns", buttons::cross);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK(isRule(sent[0], XL_RULE_GUNS, 1));
    sent = change("Everybody runs");
    CHECK_EQUAL(sent.size(), 1U);
    CHECK(isRule(sent[0], XL_RULE_RUN, 2));
    sent = change("Players can hurt each other", buttons::cross);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_PVP));
    CHECK_EQUAL(sent[0].other, 0U);
    CHECK(savedSettings().find("rule_guns=1") == std::string::npos);
}

TEST(weatherNeedsTheTimeOfTheHost) {
    start();
    static int32_t clock[3];
    clock[0] = 9;
    clock[1] = 30;
    test::put(addresses::clock, clock);
    Lan::join(true);
    Lan::frames(2);
    open("Server settings");
    auto sent = change("Weather");
    CHECK_EQUAL(sent.size(), 3U);
    CHECK(isRule(sent[0], XL_RULE_CLOCK, (9 * 60) + 30));
    CHECK(isRule(sent[1], XL_RULE_TIME, 1));
    CHECK(isRule(sent[2], XL_RULE_WEATHER, 1));
    Lan::status.rules[XL_RULE_TIME] = 1;
    sent = change("Weather");
    CHECK_EQUAL(sent.size(), 1U);
    CHECK(isRule(sent[0], XL_RULE_WEATHER, 2));
}

TEST(everythingCanBeAsUsualAgain) {
    start("rule_guns=1\nrule_jump=9\n");
    Lan::join(true);
    Lan::frames(2);
    Lan::take(Act::Command);
    open("Server settings");
    const auto sent = change("Everything as usual", buttons::cross);
    CHECK_EQUAL(sent.size(), static_cast<size_t>(XL_RULES));
    for (const OnlineBox::Order &order : sent) {
        CHECK_EQUAL(order.other, uint32_t{xl_rule_about(order.player)->normal});
    }
    const std::string saved = savedSettings();
    CHECK(saved.find("rule_guns=1") == std::string::npos);
    CHECK(saved.find("rule_jump=9") == std::string::npos);
}

TEST(theyAreNoModsOfThisPlayer) {
    start("rule_guns=1\nrule_ammo=1\n");
    Lan::join(true);
    Lan::frames(2);
    Lan::take(Act::Command);
    switchAllOff();
    Lan::frames(2);
    CHECK(Lan::take(Act::Command).empty());
    Lan::end(XL_LEFT);
    Lan::frames(3);
    Lan::join(true); /* the next game has them too */
    Lan::frames(2);
    CHECK_EQUAL(Lan::take(Act::Command).size(), 2U);
}

/* --- What the rules do --- */

TEST(everybodyJumpsAndRunsAsTheHostSays) {
    start();
    Lan::join();
    Lan::frames(2);
    CHECK_EQUAL(gameJump, 0);
    CHECK_EQUAL(gameRun, 1);
    Lan::status.rules[XL_RULE_JUMP] = 7;
    rule(XL_RULE_RUN, 3);
    CHECK_EQUAL(gameJump, 7);
    CHECK_EQUAL(gameRun, 3);

    using Move = test::Recorded<natives::entityMove>;
    static bool isJumping;
    isJumping = false;
    test::put(natives::frameTime, +[](NativeContext *context) { context->result[0].f = Lan::step; });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            constexpr int32_t nothing = 0;
            std::memcpy(context->args[1].p, &nothing, sizeof nothing);
            context->result[0].u = 2;
        });
    test::put(menu::natives::pedJumping, +[](NativeContext *context) { context->result[0].u = isJumping ? 1 : 0; });
    Move::use();
    Lan::frames(2);
    CHECK_EQUAL(Move::count, 0);
    isJumping = true;
    Lan::frames(4);
    CHECK(Move::count > 0);
    CHECK(Move::argument<Vec3>(2).z > here.z);

    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK_EQUAL(gameJump, 0);
    CHECK_EQUAL(gameRun, 1);
}

TEST(theHostDecidesAboutTheStreets) {
    start("online_streets=0\n");
    Lan::join();
    Lan::frames(2);
    const int32_t own = streetLimit;
    rule(XL_RULE_STREETS, 1);
    CHECK_EQUAL(streetLimit, 0);
    rule(XL_RULE_STREETS, 2);
    CHECK_EQUAL(streetLimit, 20);
    rule(XL_RULE_STREETS, 3);
    CHECK_EQUAL(streetLimit, noStreetLimit);
    rule(XL_RULE_STREETS, 0);
    CHECK_EQUAL(streetLimit, own);
}

TEST(nobodyGetsStars) {
    start();
    using Ignore = test::Recorded<menu::natives::crimesIgnore>;
    using Level = test::Recorded<natives::wantedLevel>;
    using Clear = test::Recorded<natives::wantedClear>;
    Ignore::use();
    Level::use();
    Clear::use();
    test::putRest(needs<Player::wantedNeeds>);
    Level::result = 3;
    Lan::join();
    Lan::frames(3);
    CHECK_EQUAL(Ignore::count, 0);
    CHECK_EQUAL(Clear::count, 0);
    rule(XL_RULE_POLICE, 1);
    CHECK(Ignore::count > 0);
    CHECK(Clear::count > 0);
}

TEST(gunsGoBackIntoThePocket) {
    start();
    using Equip = test::Recorded<natives::pedEquipWeapon>;
    test::put(
        natives::pedCurrentWeapon, +[](NativeContext *context) {
            constexpr auto gun = static_cast<uint32_t>(Weapon::Duke556);
            std::memcpy(context->args[2].p, &gun, sizeof gun);
        });
    Equip::use();
    Lan::join();
    Lan::frames(20);
    CHECK_EQUAL(Equip::count, 0);
    rule(XL_RULE_GUNS, 1);
    Lan::frames(20);
    CHECK(Equip::count > 0);
}

TEST(nobodyDiesAndAmmoLasts) {
    start();
    using Ammo = test::Recorded<menu::natives::pedInfiniteAmmo>;
    Ammo::use();
    Lan::join();
    Lan::frames(3);
    CHECK(!Lan::bodyOf(Player::current()).isInvincible);
    CHECK_EQUAL(Ammo::count, 0);
    Lan::status.rules[XL_RULE_AMMO] = 1;
    rule(XL_RULE_DEATH, 1);
    CHECK(Lan::bodyOf(Player::current()).isInvincible);
    CHECK_EQUAL(Ammo::args[2].u & 1U, 1U);
    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK(!Lan::bodyOf(Player::current()).isInvincible);
    CHECK_EQUAL(Ammo::args[2].u & 1U, 0U);
}

TEST(carsKeepToTheLimit) {
    start();
    Lan::join();
    const Vehicle car = Street::addCar(here);
    Street::sit(Player::current(), car, seats::driver);
    Lan::bodyOf(car).velocity = {.x = 50.0F};
    Lan::frames(3);
    CHECK(isClose(Lan::bodyOf(car).velocity.x, 50.0F));
    rule(XL_RULE_LIMIT, 90);
    CHECK(isClose(Lan::bodyOf(car).velocity.x, 25.0F));
    CHECK(isClose(Lan::bodyOf(car).velocity.y, 0.0F));

    Street::sit(Player::current(), car, seats::passenger); /* the driver does it */
    Lan::bodyOf(car).velocity = {.x = 50.0F};
    Lan::frames(3);
    CHECK(isClose(Lan::bodyOf(car).velocity.x, 50.0F));
}

TEST(carsGetFaster) {
    start();
    Lan::join();
    const Vehicle car = Street::addCar(here);
    Street::sit(Player::current(), car, seats::driver);
    const auto speedAfter = [&car](uint32_t button) {
        Lan::bodyOf(car).velocity = {.y = 20.0F};
        Lan::frame(button);
        Lan::frame(button);
        return Lan::bodyOf(car).velocity.y;
    };
    CHECK(isClose(speedAfter(buttons::r2), 20.0F));
    Lan::status.rules[XL_RULE_CARS] = 2;
    CHECK(speedAfter(buttons::r2) > 20.5F);
    CHECK(isClose(speedAfter(0), 20.0F));
}

TEST(aDayIsAsLongAsTheHostSays) {
    start();
    using Pace = test::Recorded<natives::timeSpeed>;
    Pace::use();
    Lan::join();
    Lan::frames(40);
    CHECK_EQUAL(Pace::count, 0);
    Lan::status.rules[XL_RULE_DAY] = 1440;
    rule(XL_RULE_DAY, 1440); /* counts only with the time of the host */
    CHECK_EQUAL(Pace::count, 0);
    rule(XL_RULE_TIME, 1);
    CHECK_EQUAL(Pace::args[0].i, 60000);
    rule(XL_RULE_TIME, 2);
    CHECK_EQUAL(Pace::args[0].i, World::endlessMinute);
    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK_EQUAL(Pace::args[0].i, World::normalMinute);
}

TEST(theTimeOfTheHostCountsForTheFirstPlayerToo) {
    start("online_same_world=0\n");
    using SetTime = test::Recorded<natives::timeSet>;
    SetTime::use();
    test::putRest(needs<World::timeNeeds>);
    static int32_t clock[3];
    clock[0] = 9;
    test::put(addresses::clock, clock);
    Lan::join(); /* as the leader */
    Lan::frames(3);
    CHECK_EQUAL(SetTime::count, 0);
    Lan::status.worldNumber = 1;
    Lan::status.world = {.time = 21 * 3600, .weather = 0};
    rule(XL_RULE_TIME, 1);
    CHECK_EQUAL(SetTime::count, 1);
    CHECK_EQUAL(SetTime::args[0].i, 21);
    Lan::take(Act::World);
    Lan::frames(320);
    CHECK(Lan::take(Act::World).empty()); /* nobody tells the host what time it is */
}

/* --- What an admin does to somebody --- */

TEST(anAdminBringsHoldsAndHeals) {
    start();
    using Freeze = test::Recorded<natives::entityFreeze>;
    Freeze::use();
    test::putRest(needs<Player::teleportNeeds>);
    Lan::join();
    Lan::frames(3);
    const Player player = Player::current();

    Lan::bodyOf(player).health = 60;
    tellOrder(XL_ORDER_HEAL);
    CHECK_EQUAL(player.health(), 200);

    Freeze::use();
    tellOrder(XL_ORDER_FREEZE, 1);
    CHECK(Freeze::count > 0);
    CHECK_EQUAL(Freeze::args[2].u & 1U, 1U);
    CHECK(test::shows("An admin holds you here."));
    tellOrder(XL_ORDER_FREEZE, 0);
    CHECK_EQUAL(Freeze::args[2].u & 1U, 0U);

    tellOrder(XL_ORDER_FREEZE, 1); /* nobody stays held when it is over */
    CHECK_EQUAL(Freeze::args[2].u & 1U, 1U);
    Lan::end(XL_LOST);
    Lan::frames(3);
    CHECK_EQUAL(Freeze::args[2].u & 1U, 0U);
}

TEST(announcementsAreLarge) {
    start();
    Lan::join();
    Lan::frames(3);
    tellOrder(XL_ORDER_ANNOUNCE, 0, "Race <b>at nine</b>");
    CHECK(test::shows("Race &lt;b&gt;at nine&lt;/b&gt;"));
    Lan::frames(320);
    CHECK(!test::shows("Race "));
}

TEST(logsInAsAnAdmin) {
    start();
    fake::Keyboard::use();
    Lan::join();
    Lan::frames(3);
    open("Admin");
    CHECK(test::shows("A player"));
    CHECK(test::choose("Heal everybody"));
    Lan::frame();
    CHECK(Lan::take(Act::Command).empty());
    CHECK(test::choose("Log in as admin"));
    fake::Keyboard::confirm("open sesame");
    Lan::frame();
    auto sent = Lan::take(Act::Command);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_LOGIN));
    CHECK_EQUAL(std::string(sent[0].text), "open sesame");
    Lan::status.level = XL_ADMIN;
    Lan::frames(3);
    CHECK(test::shows("An admin"));
    CHECK(test::choose("Heal everybody"));
    Lan::frame();
    sent = Lan::take(Act::Command);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_HEAL));
    CHECK_EQUAL(sent[0].player, int32_t{XL_NOBODY});
    CHECK(test::choose("Lift all bans"));
    Lan::frame();
    CHECK(Lan::take(Act::Command).empty()); /* asks once more */
    CHECK(test::choose("Lift all bans"));
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Command).size(), 1U);
}

TEST(theHostGivesAPassword) {
    start("online_admin=sesame\n");
    Lan::join(true);
    Lan::frames(3);
    const auto sent = Lan::take(Act::Admins);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(std::string(sent[0].password), "sesame");
}

TEST(aGuestKeepsTheirOwnPasswordToThemselves) {
    start("online_admin=sesame\n");
    Lan::join();
    Lan::frames(3);
    CHECK(Lan::take(Act::Admins).empty());
    CHECK(Lan::take(Act::Command).empty());
}

TEST(looksAfterOnePlayer) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", here + Vec3{.x = 8.0F});
    Lan::frames(5);
    open("Players");
    CHECK(test::choose("Anna"));
    CHECK(!test::select("Ban"));
    CHECK(!test::select("Admin"));
    test::press(buttons::circle);
    Lan::status.level = XL_ADMIN;
    Lan::frames(2);
    CHECK(test::choose("Anna"));
    CHECK(!test::select("Admin")); /* only the host makes others admins */
    auto sent = change("Silence", buttons::cross);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_SILENCE));
    CHECK_EQUAL(sent[0].player, anna);
    CHECK_EQUAL(sent[0].other, 1U);
    CHECK(change("Ban", buttons::cross).empty());
    sent = change("Ban", buttons::cross);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_BAN));
    test::press(buttons::circle);
    Lan::status.level = XL_OWNER;
    Lan::frames(2);
    CHECK(test::choose("Anna"));
    sent = change("Admin", buttons::cross);
    CHECK_EQUAL(sent.size(), 1U);
    CHECK_EQUAL(sent[0].number, static_cast<uint32_t>(XL_COMMAND_ADMIN));
}

/* --- Talking --- */

namespace {

const online::VoiceOptions &voiceNow() {
    return Lan::box().voice.options.value;
}

} // namespace

TEST(theMicrophoneIsOffUntilSomebodyWantsIt) {
    start();
    Lan::join();
    Lan::frames(5);
    CHECK(!voiceNow().isOn);
    open("Voice chat");
    CHECK(test::choose("Voice chat"));
    Lan::frame();
    CHECK(voiceNow().isOn);
    CHECK_EQUAL(static_cast<int>(voiceNow().talk), static_cast<int>(XL_TALK_LOUD));
    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK(!voiceNow().isOn);
}

TEST(talksWhileAButtonIsHeld) {
    start("voice_on=1\nvoice_way=1\nvoice_button=1\n");
    Lan::join();
    Lan::frames(3);
    CHECK_EQUAL(static_cast<int>(voiceNow().talk), static_cast<int>(XL_TALK_NOT));
    Lan::frame(buttons::padDown);
    Lan::frame(buttons::padDown);
    CHECK_EQUAL(static_cast<int>(voiceNow().talk), static_cast<int>(XL_TALK_ALL));
    CHECK(!voiceNow().isByRadio);
    CHECK((ol_core_pad(buttons::padDown, 0, 0, 0, 0).hidden & buttons::padDown) != 0);
    Lan::frames(2);
    CHECK_EQUAL(static_cast<int>(voiceNow().talk), static_cast<int>(XL_TALK_NOT));
}

TEST(theRadioNeedsTheButton) {
    start("voice_on=1\nvoice_button=1\nvoice_channel=5\n");
    Lan::join();
    Lan::frames(3);
    CHECK_EQUAL(voiceNow().channel, 5);
    CHECK_EQUAL(static_cast<int>(voiceNow().talk), static_cast<int>(XL_TALK_LOUD));
    CHECK(!voiceNow().isByRadio);
    Lan::frame(buttons::padDown);
    Lan::frame(buttons::padDown);
    CHECK(voiceNow().isByRadio);
    rule(XL_RULE_RADIO, 0);
    CHECK_EQUAL(voiceNow().channel, 0);
    Lan::frame(buttons::padDown);
    Lan::frame(buttons::padDown);
    CHECK(!voiceNow().isByRadio);
}

TEST(listensWithoutAMicrophone) {
    start("voice_on=1\nvoice_way=2\n");
    Lan::join();
    const int32_t anna = Lan::add("Anna", here + Vec3{.x = 8.0F});
    Lan::frames(3);
    CHECK(voiceNow().isOn);
    CHECK(!voiceNow().hasMicrophone);
    Lan::box().voice.speakers = static_cast<uint32_t>(Device::Works);
    Lan::box().voice.talking.write({.players = 1U << static_cast<uint32_t>(anna)});
    Lan::frames(3);
    CHECK(test::shows("))) "));
    CHECK(test::shows("Anna"));
    CHECK(lan::isTalking(anna));
    CHECK_EQUAL(voiceNow().muted, 0U);
    open("Players");
    CHECK(test::choose("Anna"));
    CHECK(test::choose("Mute"));
    Lan::frames(2);
    CHECK_EQUAL(voiceNow().muted, 1U << static_cast<uint32_t>(anna));
}

TEST(saysWhatIsWrongWithTheMicrophone) {
    start("voice_on=1\n");
    Lan::join();
    Lan::frames(3);
    open("Voice chat");
    const auto shows = [](Device device, const char *text) {
        Lan::box().voice.microphone = static_cast<uint32_t>(device);
        Lan::frames(3);
        return test::shows(text);
    };
    CHECK(shows(Device::Missing, "None found. Plug in a headset"));
    CHECK(shows(Device::Silenced, "Muted. Press the button on the controller"));
    Lan::box().voice.microphoneProblem = static_cast<int32_t>(0x80260104U);
    CHECK(shows(Device::Failed, "80260104"));
    CHECK(shows(Device::Works, "Works "));
    CHECK(test::shows("Up to 40 m away"));
    rule(XL_RULE_VOICE, 0);
    Lan::frames(2);
    CHECK(test::shows("No voices in this game"));
}
