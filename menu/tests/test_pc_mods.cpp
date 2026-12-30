#include "check.hpp"
#include "fake_files.hpp"
#include "fake_mod_room.hpp"
#include "fake_street.hpp"

#include "pcmods/mod.hpp"
#include "pcmods/pcmods.hpp"

#include <cstring>
#include <string>

/* Mods for the PC, with the sample that comes with the menu. */

using namespace ol;

namespace {

using Street = FakeStreet;

constexpr uint8_t sample[] = {
#include "pc_mod/vexx_test.inc"
};

constexpr uint64_t playerPed = 0x6471F11FF69D8A77;
constexpr uint64_t offsetFromEntity = 0x4F1ED7B7E7660CD7;
constexpr uint64_t headingOfEntity = 0x91D0AAF83DCF226A;

/* A whole vector is two arguments. */
void answerOffset(NativeContext *context) {
    CHECK_EQUAL(context->argumentCount, 4);
    CHECK(context->args[0].u == fake::player.lo && context->args[1].u == fake::player.hi);
    Vec3 distance;
    std::memcpy(&distance, &context->args[2], sizeof distance);
    const Vec3 place = fake::playerPosition + distance;
    std::memcpy(static_cast<void *>(&context->result[0]), &place, sizeof place);
}

void prepare() {
    FakeFiles::clear();
    FakeFiles::mods()["vexx-test.asi"] = std::string(reinterpret_cast<const char *>(sample), sizeof sample);
    FakeFiles::mods()["vexx-test.ini"] = "[Text]\nsize=40\n";
    FakeFiles::mods()["readme.txt"] = "no mod";
    test::start();
    Street::use();
    Street::addPerson();
    test::putRest(needs<vehicleNeeds, personNeeds>);
    FakeModRoom::use({FakeModRoom::native(playerPed, fake::playerHandle),
                      FakeModRoom::native(offsetFromEntity, answerOffset),
                      FakeModRoom::native(headingOfEntity, +[](NativeContext *context) { context->result[0].f = 0; })});
}

void frames(int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::game.clock += 33'000;
        FakeFiles::frames(1);
    }
}

void openPage() {
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("PC mods (.asi, .dll)"));
    frames(5);
}

void switchOn() {
    openPage();
    CHECK(test::choose("vexx-test"));
    frames(5);
}

} // namespace

TEST(runsAPcModFromThePage) {
    prepare();
    openPage();
    CHECK(!test::select("readme"));
    CHECK(!pcMods::isAnyOn());
    CHECK(test::choose("vexx-test"));
    frames(5);
    CHECK(pcMods::isAnyOn());
    CHECK_EQUAL(std::string(pcMods::files[0].problem), "");
    CHECK_EQUAL(std::string(pcMods::message), "The test mod has started");
    CHECK(test::shows("The test mod is on: F7 for a car"));
    CHECK(test::shows("PC mod works: 0 s, you are at 1.5, -2.2, 30.0"));
    frames(180);
    CHECK(!test::shows("The test mod is on: F7 for a car"));
    CHECK(test::shows("PC mod works: 6 s, you are at 1.5, -2.2, 30.0"));

    /* It is asked to end, and what it did is gone. */
    CHECK(test::select("vexx-test"));
    test::press(buttons::cross);
    frames(5);
    CHECK(!pcMods::isAnyOn());
    CHECK_EQUAL(std::string(pcMods::message), "The test mod has ended");
    CHECK(!test::shows("PC mod works"));
    CHECK(!test::select("Vexx Test Mod"));
}

TEST(givesPcModsTheirKeys) {
    prepare();
    switchOn();
    CHECK(test::choose("Press a key"));
    const int32_t before = Street::next;
    Street::addModel(static_cast<uint64_t>(VehicleModel::Banshee));
    CHECK(test::choose("F7"));
    frames(30);
    CHECK_EQUAL(Street::next, before + 1);
    CHECK_EQUAL(std::string(pcMods::message), "The test mod made a Banshee");
    Street::addModel(0x1CFE14F55D98CE23);
    CHECK(test::choose("F8"));
    frames(30);
    CHECK_EQUAL(std::string(pcMods::message), "The test mod made a dog");
    CHECK_EQUAL(Street::next, before + 2);
    CHECK(test::choose("F9"));
    frames(5);
    CHECK(!test::shows("PC mod works"));

    /* What a mod made goes away with it. */
    pcMods::stopAll();
    frames(40);
    CHECK(!pcMods::isAnyOn());
    CHECK(Street::isGone(Street::Entities::entity(before)));
    CHECK(Street::isGone(Street::Entities::entity(before + 1)));
}

TEST(showsThePagesOfPcMods) {
    prepare();
    switchOn();
    CHECK(!test::select("About This Mod")); /* another page leads to it */
    CHECK(test::choose("Vexx Test Mod"));
    Street::Entities::listAs(EntityKind::Person);
    CHECK(test::choose("Count who is near"));
    frames(3);
    CHECK(std::string(pcMods::message).starts_with("1 people and "));
    CHECK(test::choose("Show the text (F9)"));
    frames(3);
    CHECK(!test::shows("PC mod works"));
    CHECK(test::select("Color"));
    test::press(buttons::padRight);
    frames(40);
    CHECK(test::shows("Pink"));
    CHECK(FakeFiles::mods()["vexx-test.ini"].find("color=1") != std::string::npos);
    CHECK(FakeFiles::mods()["vexx-test.ini"].find("size=40") != std::string::npos);
    CHECK(test::choose("About"));
    CHECK(test::shows("A test from XyraLScripts"));

    /* The page that is open may go away. */
    pcMods::stopAll();
    frames(40);
    CHECK(!test::shows("A test from XyraLScripts"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::select("vexx-test"));
}

TEST(usesTheControllerAsAKeyboard) {
    prepare();
    switchOn();
    CHECK(test::select("Controller as keyboard"));
    test::press(buttons::padRight);
    CHECK_EQUAL(pcMods::padMode, 1);
    test::press(test::openCombo);
    test::frames(3);
    const uint32_t hidden = test::frame(buttons::padUp);
    CHECK((hidden & buttons::padUp) != 0);
    test::frame(buttons::padUp);
    CHECK(isPcKeyDown(0x26));
    CHECK(isPcKeyDown(0xCB)); /* and as the button of a controller */
    test::frames(2);
    CHECK(!isPcKeyDown(0x26));
    pcMods::stopAll();
    test::frames(3);
    CHECK((test::frame(buttons::padUp) & buttons::padUp) == 0);
}

TEST(saysWhyAPcModDoesNotStart) {
    prepare();
    FakeFiles::mods()["broken.dll"] = "MZ but nothing else";
    openPage();
    CHECK(test::choose("broken"));
    frames(5);
    CHECK_EQUAL(std::string(pcMods::files[0].problem), "This is not a mod file");
    CHECK(!pcMods::isAnyOn());
    CHECK(test::select("Problem"));
    CHECK(test::shows("This is not a mod file"));
}

TEST(tellsWhenPcModsAreNotPossible) {
    prepare();
    test::game.host.mods = {.isPossible = true};
    openPage();
    CHECK(test::select("Not ready yet"));
    CHECK(!test::select("vexx-test"));
    prepare();
    test::game.host.mods = {};
    openPage();
    CHECK(test::select("Not possible in this copy"));
    CHECK(test::select("Works best with"));
}

TEST(disablesPcModsWithTheOthers) {
    prepare();
    switchOn();
    pcMods::stopAll();
    frames(5);
    CHECK(!pcMods::isAnyOn());
    CHECK(pcMods::undoStopAll());
    frames(5);
    CHECK(pcMods::isAnyOn());
    CHECK(test::shows("PC mod works"));
    CHECK(!pcMods::undoStopAll());
    /* A new game starts without any. */
    prepare();
    frames(5);
    CHECK(!pcMods::isAnyOn());
}
