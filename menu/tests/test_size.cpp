#include "check.hpp"
#include "fake_camera.hpp"
#include "fake_street.hpp"

#include "ol/ol.hpp"

#include <cmath>
#include <cstring>

/* Giant and tiny vehicles, and the size of placed objects. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Entities = Street::Entities;

constexpr size_t acrossField = 0x5c;
constexpr size_t upwardsField = 0x6c;
constexpr size_t heightField = 0x78;
constexpr size_t idField = 0x9c;

FakeCamera *camera;

/* What the first car is drawn with. The last one keeps a copy of where the car is. */
alignas(16) uint8_t drawnData[0x400];
alignas(16) uint8_t drawnOwner[0x400];
alignas(16) uint8_t drawing[0x1000];
constexpr size_t copyPlace = 0x160;
constexpr size_t copyAcross = copyPlace + 0x1c;
constexpr size_t copyUpwards = copyPlace + 0x2c;

float readCopy(size_t place) {
    float value;
    std::memcpy(&value, drawing + place, sizeof value);
    return value;
}

void useDrawing() {
    const auto owner = reinterpret_cast<uintptr_t>(drawnOwner) | 2U;
    const auto last = reinterpret_cast<uintptr_t>(drawing);
    std::memset(drawnData, 0, sizeof drawnData);
    std::memset(drawnOwner, 0, sizeof drawnOwner);
    std::memset(drawing, 0, sizeof drawing);
    std::memcpy(drawnData + 8, &owner, sizeof owner);
    std::memcpy(drawnOwner + 0x28, &last, sizeof last);
    test::put(
        menu::addresses::vehicleDrawing,
        +[](uint32_t number) { return number == 0 ? reinterpret_cast<uintptr_t>(drawnData) : uintptr_t{0}; });
}

float read(int32_t slot, size_t field) {
    float value;
    std::memcpy(&value, reinterpret_cast<const void *>(Entities::object(slot) + field), sizeof value);
    return value;
}

bool isNear(float value, float wanted) {
    return std::fabs(value - wanted) < 0.001F;
}

/* How much bigger than normal. */
bool hasSize(int32_t slot, float more) {
    return isNear(read(slot, acrossField), more) && isNear(read(slot, upwardsField), more);
}

void picture() {
    test::frame();
    camera->update();
}

/* The player drives the first car, and the second one passes. */
void openPage() {
    test::start();
    Street::use();
    camera = &FakeCamera::use();
    const Vehicle own = Street::addCar();
    Street::addCar(fake::playerPosition + Vec3{.x = 20.0F});
    Street::sit(Player::current(), own, seats::driver);
    test::putRest(needs<natives::lastVehicle>);
    useDrawing();
    Entities::set(0, 0x60, Vec3{.z = 1.0F});
    Entities::set(1, 0x60, Vec3{.z = 1.0F});
    test::openMenu();
    CHECK(test::choose("Vehicles Menu"));
    CHECK(test::choose("Vehicle size"));
    CHECK(test::select("Vehicle size (%)"));
}

void press(uint32_t button, int32_t times) {
    for (int32_t i = 0; i < times; i++) {
        test::press(button);
    }
}

} // namespace

TEST(startsWithTheNormalSize) {
    openPage();
    picture();
    CHECK(camera->isNormal());
    CHECK(hasSize(0, 0.0F));
}

TEST(makesTheVehicleAGiant) {
    openPage();
    press(buttons::padRight, 10);
    picture();
    CHECK(!camera->isNormal());
    CHECK(hasSize(0, 1.0F));
    CHECK(hasSize(1, 0.0F));

    CHECK(test::choose("Normal size"));
    test::frames(3);
    camera->update();
    CHECK(hasSize(0, 0.0F));
    test::frames(20);
    CHECK(camera->isNormal());
}

TEST(makesTheVehicleAToy) {
    openPage();
    press(buttons::padLeft, 20);
    picture();
    CHECK(hasSize(0, -0.8F)); /* the smallest is a fifth */
    CHECK(test::choose("Normal size"));
    test::frames(20);
    CHECK(hasSize(0, 0.0F));
}

/* The game writes the place of a moving vehicle in each frame, and leaves one that stands still alone. */
TEST(putsAGiantOnTheRoadAndLeavesItThere) {
    openPage();
    Street::setLowest(-0.5F);
    const float ground = read(0, heightField);
    press(buttons::padRight, 10);
    picture();
    const float high = read(0, heightField);
    CHECK_EQUAL(high, ground + 0.5F); /* its lowest point is a metre below its middle now */
    for (int32_t i = 0; i < 50; i++) {
        picture();
    }
    CHECK(isNear(read(0, heightField), high));

    CHECK(test::choose("Normal size"));
    test::frames(3);
    camera->update();
    CHECK(isNear(read(0, heightField), ground));
}

TEST(resizesEverybody) {
    openPage();
    press(buttons::padRight, 10);
    CHECK(test::choose("All vehicles near me"));
    picture();
    CHECK(hasSize(0, 1.0F));
    CHECK(hasSize(1, 1.0F));
    CHECK(test::choose("All vehicles near me"));
    test::frames(20);
    CHECK(hasSize(0, 1.0F));
    CHECK(hasSize(1, 0.0F));
    CHECK(test::choose("Normal size"));
    test::frames(20);
}

/* Another vehicle can take the place of one that is gone. */
TEST(leavesAnotherVehicleInTheSamePlaceAlone) {
    openPage();
    press(buttons::padRight, 10);
    picture();
    Entities::set(0, idField, 0x7777U);
    Entities::set(0, acrossField, 0.0F);
    Entities::set(0, upwardsField, 0.0F);
    camera->update();
    CHECK(hasSize(0, 0.0F));
    CHECK(test::choose("Normal size"));
    test::frames(20);
}

TEST(resizesTheCopyThatTheCarIsDrawnFrom) {
    openPage();
    std::memcpy(drawing + copyPlace, reinterpret_cast<const void *>(Entities::object(0) + 0x40), 0x40);
    press(buttons::padRight, 10);
    picture();
    CHECK(isNear(readCopy(copyAcross), 0.0F)); /* not in the first way */
    CHECK(test::select("How it is done"));
    test::press(buttons::padRight);
    for (int32_t i = 0; i < 100; i++) {
        picture();
    }
    CHECK(isNear(readCopy(copyAcross), 1.0F));
    CHECK(isNear(readCopy(copyUpwards), 1.0F));
    CHECK(hasSize(0, 1.0F));
    CHECK(test::logged("vehicle size: way 2"));
    CHECK(test::logged("copies d0x160"));

    CHECK(test::choose("Normal size"));
    test::frames(20);
    CHECK(isNear(readCopy(copyAcross), 0.0F));
    CHECK(test::select("How it is done"));
    test::press(buttons::padLeft);
}

/* Should a kind of vehicle have something else there, it is not lost. */
TEST(givesBackWhatTheGameHadThere) {
    constexpr uint32_t flags = 0x40;
    openPage();
    Entities::set(0, acrossField, flags);
    press(buttons::padRight, 10);
    picture();
    CHECK(hasSize(0, 1.0F));
    CHECK(test::choose("Normal size"));
    test::frames(20);
    uint32_t now;
    std::memcpy(&now, reinterpret_cast<const void *>(Entities::object(0) + acrossField), sizeof now);
    CHECK_EQUAL(now, flags);
}

/* As after the menu was started again in the middle of it. */
TEST(knowsItsOwnSizeFromAnEarlierStart) {
    openPage();
    Entities::set(0, acrossField, 2.0F);
    Entities::set(0, upwardsField, 2.0F);
    press(buttons::padRight, 10);
    picture();
    CHECK(hasSize(0, 1.0F));
    CHECK(test::choose("Normal size"));
    test::frames(20);
    CHECK(hasSize(0, 0.0F));
}

/* Many vehicles at once must not mix up their heights, or parked ones would go up and up. */
TEST(keepsTheHeightsOfAllVehiclesApart) {
    constexpr uint32_t similar = 0x100;
    openPage();
    Street::setLowest(-0.5F);
    Entities::set(1, idField, similar);
    const float ground = read(1, heightField);
    CHECK(test::choose("All vehicles near me"));
    CHECK(test::select("Vehicle size (%)"));
    press(buttons::padRight, 10);
    for (int32_t i = 0; i < 50; i++) {
        picture();
    }
    CHECK_EQUAL(read(0, heightField), ground + 0.5F);
    CHECK_EQUAL(read(1, heightField), ground + 0.5F);
    CHECK(test::choose("Normal size"));
    test::frames(20);
    CHECK_EQUAL(read(1, heightField), ground);
}
