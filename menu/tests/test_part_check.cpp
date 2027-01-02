#include "check.hpp"
#include "fake_car.hpp"

#include "ol/ol.hpp"
#include "vehicle/part_check.hpp"

/* Parts of a vehicle that the game leaves out or takes off again. */

using namespace ol;

namespace {

constexpr auto unnamed = static_cast<PartSlot>(0x12345678); /* the menu has no name for it */

enum PartId : uint32_t {
    OwnRims = 10,
    Rims = 11,
    OtherRims = 12,
    OwnBumper = 20,
    Bumper = 21,
    OwnSpoiler = 30,
    Spoiler = 31,
    OwnExtra = 40,
    Extra = 41,
    OwnRearRims = 50,
    OwnSize = 60,
    Tint = 70,
    Shade = 71,
};

bool comesOff(PartSlot slot) {
    return slot != PartSlot::Rims && slot != unnamed;
}

void putCar(const std::vector<uint32_t> &worn) {
    FakeCar::use(
        {
            {.id = OwnRims, .slot = PartSlot::Rims},
            {.id = Rims, .slot = PartSlot::Rims},
            {.id = OtherRims, .slot = PartSlot::Rims},
            {.id = OwnBumper, .slot = PartSlot::RearBumper},
            {.id = Bumper, .slot = PartSlot::RearBumper},
            {.id = OwnSpoiler, .slot = PartSlot::Spoiler},
            {.id = Spoiler, .slot = PartSlot::Spoiler},
            {.id = OwnExtra, .slot = unnamed},
            {.id = Extra, .slot = unnamed},
            {.id = OwnRearRims, .slot = PartSlot::RearRims},
            {.id = OwnSize, .slot = PartSlot::RimSize},
            {.id = Tint, .slot = PartSlot::WindowTint},
            {.id = Shade, .slot = PartSlot::WindowShade},
        },
        worn);
}

Vehicle startWithCar(const std::vector<uint32_t> &worn) {
    test::start();
    putCar(worn);
    test::putRest(needs<Vehicle::partNeeds>);
    test::frames(200); /* until nothing of the last test is left */
    putCar(worn);
    return Player::current().lastVehicle();
}

void wearLook(const Vehicle &car, std::initializer_list<uint32_t> ids) {
    std::vector<VehiclePart> parts;
    for (const uint32_t id : ids) {
        parts.push_back(partOf(id));
    }
    part_check::wearLook(car, {parts.data(), static_cast<int32_t>(parts.size())}, comesOff);
}

} // namespace

TEST(wearsALookAtOnce) {
    const Vehicle car = startWithCar({OwnRims, OwnBumper, OwnSpoiler});
    wearLook(car, {Rims, Bumper});
    CHECK(FakeCar::wears(Rims) && FakeCar::wears(Bumper));
    CHECK(!FakeCar::wears(OwnSpoiler));
    CHECK_EQUAL(FakeCar::wornParts(), 2U);
    test::frames(200);
    CHECK_EQUAL(FakeCar::addCount(), 2); /* nothing to do again */
    CHECK(test::game.help.find("old ones") == std::string::npos);
}

TEST(putsPartsOnAgainThatTheGameLeftOut) {
    const Vehicle car = startWithCar({OwnRims, OwnBumper});
    FakeCar::refuse(Rims, 2);
    wearLook(car, {Rims, Bumper});
    CHECK(!FakeCar::wears(Rims));
    test::frames(40);
    CHECK(FakeCar::wears(Rims));
    CHECK(!FakeCar::wears(OwnRims));
}

TEST(givesTheOldWheelsBackWhenTheNewOnesNeverCome) {
    const Vehicle car = startWithCar({OwnRims, OwnBumper});
    FakeCar::refuse(Rims, 1000);
    wearLook(car, {Rims, Bumper});
    test::frames(200);
    CHECK(FakeCar::wears(OwnRims) && FakeCar::wears(Bumper));
    CHECK(test::game.help.find("old ones are back") != std::string::npos);
    const int32_t adds = FakeCar::addCount();
    test::frames(400);
    CHECK_EQUAL(FakeCar::addCount(), adds); /* it does not go on forever */
}

TEST(givesTheOldWheelsBackAfterSeveralLooks) {
    const Vehicle car = startWithCar({OwnRims});
    FakeCar::refuse(Rims, 1000);
    FakeCar::refuse(OtherRims, 1000);
    wearLook(car, {Rims});
    test::frames(5);
    wearLook(car, {OtherRims, Spoiler});
    test::frames(200);
    CHECK(FakeCar::wears(OwnRims) && FakeCar::wears(Spoiler));
}

TEST(keepsItsOwnBodyWhenALookHasNone) {
    const Vehicle car = startWithCar({OwnRims, OwnBumper, OwnSpoiler, OwnSize});
    wearLook(car, {Rims, Bumper});
    wearLook(car, {Spoiler});
    CHECK(FakeCar::wears(OwnRims) && FakeCar::wears(OwnBumper) && FakeCar::wears(OwnSize));
    CHECK(FakeCar::wears(Spoiler));
    CHECK_EQUAL(FakeCar::wornParts(), 4U);
}

TEST(takesOffWhatAnEarlierLookPutOn) {
    const Vehicle car = startWithCar({OwnRims});
    FakeCar::keepApart(Extra, Rims); /* a part without a name that the other wheels do not go with */
    wearLook(car, {OtherRims, Extra});
    CHECK(FakeCar::wears(Extra));
    wearLook(car, {Rims});
    CHECK(!FakeCar::wears(Extra));
    CHECK(FakeCar::wears(Rims));
}

TEST(bringsBackItsOwnPartsWithoutAName) {
    const Vehicle car = startWithCar({OwnRims, OwnExtra});
    wearLook(car, {Rims, Extra});
    CHECK(!FakeCar::wears(OwnExtra));
    wearLook(car, {Rims});
    CHECK(FakeCar::wears(OwnExtra) && !FakeCar::wears(Extra));
}

TEST(usesTheNewWheelsOnBothAxles) {
    const Vehicle car = startWithCar({OwnRims, OwnRearRims});
    wearLook(car, {Spoiler});
    CHECK(FakeCar::wears(OwnRearRims));
    wearLook(car, {Rims});
    CHECK(!FakeCar::wears(OwnRearRims));
}

TEST(putsWheelsBackThatVanishLater) {
    const Vehicle car = startWithCar({OwnRims});
    part_check::fit(car, partOf(Rims));
    CHECK(FakeCar::wears(Rims));
    FakeCar::lose(Rims);
    test::frames(20);
    CHECK(FakeCar::wears(Rims));
}

TEST(leavesPartsOffThatDoNotGoTogether) {
    const Vehicle car = startWithCar({OwnRims});
    FakeCar::keepApart(Shade, Tint);
    part_check::fit(car, partOf(Tint));
    part_check::fit(car, partOf(Shade));
    test::frames(200);
    CHECK(FakeCar::wears(Shade) && !FakeCar::wears(Tint));
    CHECK_EQUAL(FakeCar::addCount(), 2);
}

TEST(leavesAPartOffThatThePlayerTookOff) {
    const Vehicle car = startWithCar({OwnRims, OwnBumper});
    part_check::fit(car, partOf(Bumper));
    part_check::takeOff(car, PartSlot::RearBumper);
    test::frames(200);
    CHECK(!FakeCar::wears(Bumper) && !FakeCar::wears(OwnBumper));
}

TEST(stopsWhenTheCarIsGone) {
    const Vehicle car = startWithCar({OwnRims});
    FakeCar::refuse(Rims, 1000);
    part_check::fit(car, partOf(Rims));
    test::put(addresses::entityObject, +[](const Handle * /*entity*/) { return uintptr_t{0}; });
    const int32_t adds = FakeCar::addCount();
    test::frames(200);
    CHECK_EQUAL(FakeCar::addCount(), adds);
}
