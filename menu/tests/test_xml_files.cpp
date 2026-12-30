#include "check.hpp"
#include "fake_files.hpp"
#include "fake_keyboard.hpp"
#include "fake_street.hpp"

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

/* Maps, cars and outfits from files. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Entities = Street::Entities;
using Hold = test::Recorded<menu::natives::entityHold>;
using Scale = test::Recorded<menu::natives::objectScale>;

constexpr uint64_t cone = hashOf("prop_am_roadcone_01a");
constexpr uint64_t ramp = hashOf("prop_am_bike_ramp_01a");

const uint32_t objectQueue[8] = {0, 0, 0, 0, 0, 0, 0, 4};
const void *queuePointer = objectQueue;
detail::PropOptions lastProp;
int32_t propCount;

int32_t createObject(uintptr_t /*queue*/, const detail::PropOptions *options, const void *, const void *, void *,
                     detail::PropUnusedOptions) {
    alignas(8) static uint8_t archetypes[Street::size][0x80];
    std::memcpy(&lastProp, options, sizeof lastProp);
    const Vec3 place = {.x = options->position[0], .y = options->position[1], .z = options->position[2]};
    const int32_t slot = Street::next++;
    const void *const archetype = archetypes[slot];
    std::memcpy(archetypes[slot] + 0x60, &options->model, sizeof options->model);
    Entities::set(slot, 0x20, archetype);
    Entities::set(slot, 0x30, EntityKind::Object);
    Entities::set(slot, 0x9c, static_cast<uint32_t>(slot));
    Entities::set(slot, 0x40, options->right);
    Entities::set(slot, 0x50, options->forward);
    Entities::set(slot, 0x60, options->up);
    Entities::set(slot, 0x5c, 0.0F);
    Street::place(slot, place);
    propCount++;
    return 0;
}

void openPage() {
    test::start();
    fake::Keyboard::use();
    Street::use();
    Street::addPerson();
    Entities::listAs(EntityKind::Object);
    Hold::use();
    Scale::use();
    propCount = 0;
    Street::addModel(0);
    test::put(addresses::objectCreate, createObject);
    test::put(addresses::objectQueue, &queuePointer);
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 1; });
    test::put(menu::natives::entityAttached, +[](NativeContext *context) { context->result[0].u = 0; });
    test::putRest(needs<propNeeds, Entity::removeNeeds, menu::natives::entityHold, menu::natives::objectScale,
                        natives::entityKeep, Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("XML files"));
    FakeFiles::frames(5);
}

std::string placement(const char *model, const std::string &more) {
    return std::string("<Placement><HashName>") + model + "</HashName>" + more + "</Placement>";
}

std::string at(float x, float y, float z, const char *turn = "<Pitch>0</Pitch><Roll>0</Roll><Yaw>0</Yaw>") {
    return "<PositionRotation><X>" + std::to_string(x) + "</X><Y>" + std::to_string(y) + "</Y><Z>" + std::to_string(z) +
           "</Z>" + turn + "</PositionRotation>";
}

const std::string start = "<?xml version=\"1.0\"?><SpoonerPlacements>";
const std::string end = "</SpoonerPlacements>";

bool isNear(float value, float wanted) {
    return std::fabs(value - wanted) < 0.01F;
}

} // namespace

TEST(showsTheXmlFiles) {
    FakeFiles::clear();
    openPage();
    CHECK(test::shows("No files yet"));
    FakeFiles::xml()["skate park.xml"] = "<a/>";
    CHECK(test::choose("Look for new files"));
    FakeFiles::frames(5);
    CHECK(test::select("skate park"));
}

TEST(buildsAMapWhereItBelongs) {
    FakeFiles::clear();
    const Vec3 near = fake::playerPosition + Vec3{.x = 20.0F};
    FakeFiles::xml()["map.xml"] =
        start +
        placement("prop_am_roadcone_01a", "<Type>3</Type><FrozenPos>false</FrozenPos>" + at(near.x, near.y, near.z)) +
        placement("prop_am_bike_ramp_01a",
                  "<Type>3</Type><FrozenPos>true</FrozenPos><Scale>2</Scale>" +
                      at(near.x, near.y + 9.0F, near.z, "<Pitch>30</Pitch><Roll>0</Roll><Yaw>90</Yaw>")) +
        end;
    openPage();
    CHECK(test::choose("map"));
    FakeFiles::frames(150);
    CHECK_EQUAL(propCount, 2);
    CHECK_EQUAL(lastProp.model, ramp);
    CHECK(isNear(lastProp.position[1], near.y + 9.0F));
    /* Turned to the west, and with the nose up. */
    CHECK(isNear(lastProp.forward[0], -0.866F) && isNear(lastProp.forward[1], 0.0F) &&
          isNear(lastProp.forward[2], 0.5F));
    CHECK(isNear(lastProp.right[1], 1.0F));
    CHECK(isNear(lastProp.up[0], 0.5F) && isNear(lastProp.up[2], 0.866F));
    CHECK_EQUAL(Hold::count, 2);
    CHECK_EQUAL(Hold::args[2].u, 1U);
    CHECK_EQUAL(Scale::count, 1);
    CHECK(test::select("Last file"));
    CHECK(test::shows("2 of 2 placed"));

    CHECK(test::choose("Remove the maps"));
    CHECK(Street::isGone(Entities::entity(1)));
    CHECK(Street::isGone(Entities::entity(2)));
}

/* A map from GTA 5 is made for another city, and some of its things are not in this game. */
TEST(buildsAMapBeforeThePlayer) {
    FakeFiles::clear();
    FakeFiles::xml()["old.xml"] =
        start + "<ReferenceCoords><X>-3000</X><Y>5000</Y><Z>40</Z></ReferenceCoords>" +
        placement("prop_am_roadcone_01a", "<ModelHash>0x3a8b1c2d</ModelHash>" + at(-3000.0F, 5002.0F, 40.0F)) +
        placement("", "<ModelHash>0x12345678</ModelHash>" + at(-3000.0F, 5000.0F, 40.0F)) + end;
    openPage();
    CHECK(test::select("Put maps"));
    test::press(buttons::padRight);
    CHECK(test::choose("old"));
    FakeFiles::frames(150);
    CHECK_EQUAL(propCount, 1);
    CHECK_EQUAL(lastProp.model, cone);
    const Vec3 forward = Street::person(0).forward();
    CHECK(isNear(lastProp.position[1], fake::playerPosition.y + (8.0F * forward.y) + 2.0F));
    CHECK(isNear(lastProp.position[2], fake::playerPosition.z - 1.0F));
    CHECK(test::select("Last file"));
    CHECK(test::shows("1 of 1 placed, 1 not in GTA 6"));
    CHECK(test::select("Put maps"));
    test::press(buttons::padLeft);
}

TEST(saysWhatIsWrongWithAFile) {
    FakeFiles::clear();
    FakeFiles::xml()["a text.xml"] = "hello";
    FakeFiles::xml()["clothes.xml"] = "<OutfitPedData><ModelHash>1</ModelHash></OutfitPedData>";
    FakeFiles::xml()["empty.xml"] = start + end;
    FakeFiles::xml()["other.xml"] = "<html></html>";
    FakeFiles::xml()["old car.xml"] = "<Vehicle><ModelHash>0xB779A091</ModelHash></Vehicle>";
    openPage();
    const auto says = [](const char *file, const char *text) {
        CHECK(test::choose(file));
        FakeFiles::frames(5);
        CHECK(test::select("Last file"));
        CHECK(test::shows(text));
    };
    says("a text", "This is not an XML file.");
    says("clothes", "This outfit is for GTA 5.");
    says("empty", "There is nothing in this map");
    says("other", "This kind of XML file is not known");
    says("old car", "The car could not be loaded.");
}

TEST(savesAMapThatCanBeLoadedAgain) {
    FakeFiles::clear();
    const Vec3 near = fake::playerPosition + Vec3{.x = 5.0F};
    FakeFiles::xml()["one.xml"] =
        start +
        placement("prop_am_bike_ramp_01a",
                  at(near.x, near.y, near.z, "<Pitch>-20</Pitch><Roll>35</Roll><Yaw>-120</Yaw>")) +
        end;
    openPage();
    CHECK(test::choose("Save what I spawned as a map"));
    CHECK_EQUAL(fake::Keyboard::opened, 0); /* there is nothing to save */
    CHECK(test::choose("one"));
    FakeFiles::frames(150);
    const detail::PropOptions first = lastProp;
    CHECK(test::choose("Save what I spawned as a map"));
    CHECK_EQUAL(fake::Keyboard::opened, 1);
    fake::Keyboard::confirm("one");
    FakeFiles::frames(10);
    CHECK(FakeFiles::xml().contains("one 2.xml")); /* the other one is still there */
    CHECK(test::choose("Remove the maps"));

    CHECK(test::choose("Look for new files"));
    FakeFiles::frames(5);
    CHECK(test::choose("one 2"));
    FakeFiles::frames(150);
    CHECK_EQUAL(propCount, 2);
    CHECK_EQUAL(lastProp.model, ramp);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(isNear(lastProp.position[i], first.position[i]));
        CHECK(isNear(lastProp.right[i], first.right[i]));
        CHECK(isNear(lastProp.forward[i], first.forward[i]));
        CHECK(isNear(lastProp.up[i], first.up[i]));
    }
}

TEST(loadsTheSampleMap) {
    std::ifstream file("menu/samples/xml/ramp-and-cones.xml");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    CHECK(!text.empty());
    FakeFiles::clear();
    FakeFiles::xml()["ramp-and-cones.xml"] = text;
    openPage();
    CHECK(test::select("Put maps"));
    test::press(buttons::padRight);
    CHECK(test::choose("ramp-and-cones"));
    FakeFiles::frames(200);
    CHECK_EQUAL(propCount, 10);
    CHECK_EQUAL(lastProp.model, ramp);
    CHECK(test::select("Last file"));
    CHECK(test::shows("10 of 10 placed"));
}

/* The game never says that a model is not there, so waiting for one takes ten seconds. */
TEST(skipsWhatTheGameDoesNotHave) {
    FakeFiles::clear();
    const Vec3 near = fake::playerPosition + Vec3{.x = 20.0F};
    FakeFiles::xml()["map.xml"] = start + placement("prop_of_gta_5", at(near.x, near.y, near.z)) +
                                  placement("prop_am_roadcone_01a", at(near.x, near.y, near.z)) + end;
    openPage();
    Street::addModel(cone);
    CHECK(test::choose("map"));
    FakeFiles::frames(150);
    CHECK_EQUAL(propCount, 1);
    CHECK_EQUAL(lastProp.model, cone);
    CHECK(test::select("Last file"));
    CHECK(test::shows("1 of 2 placed, 1 not in GTA 6"));
}
