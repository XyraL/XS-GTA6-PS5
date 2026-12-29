#include "core/spawn_abi.hpp"
#include "groups.hpp"
#include "vehicle/personal.hpp"

#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include <cstring>

/* What the menu does with new vehicles. The base tests how they are made. */

using namespace ol;

namespace {

using ModelRequest = test::Recorded<natives::modelRequest>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using ModelRelease = test::Recorded<natives::modelRelease>;
using IntoVehicle = test::Recorded<natives::pedIntoVehicle>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using Keep = test::Recorded<natives::entityKeep>;
using KeepEngine = test::Recorded<natives::vehicleKeepEngine>;
using StartEngine = test::Recorded<natives::vehicleStartEngine>;
using OnGround = test::Recorded<natives::vehicleOnGround>;
using SetVelocity = test::Recorded<natives::entitySetVelocity>;
using LastVehicle = test::Recorded<natives::lastVehicle>;
using Vehicles = test::FakeEntities<3>;

constexpr int32_t queued = 5;
constexpr int32_t spawned = 1; /* the slot of the new vehicle */
constexpr int32_t next = 2;    /* and of the one after it */

constexpr size_t archetypeField = 0x20;
constexpr size_t kindField = 0x30;
constexpr size_t idField = 0x9c;
constexpr size_t modelField = 0x60;

alignas(8) uint8_t archetype[0x80];
int32_t requests;
uint64_t requested;
Vec3 requestedPlace;
uintptr_t deleted;

int32_t create(const detail::VehicleOptions *options, const void * /*extras*/, detail::VehicleAnswer *answer) {
    requests++;
    constexpr size_t placeField = 0x20;
    std::memcpy(&requested, options, sizeof requested);
    std::memcpy(&requestedPlace, reinterpret_cast<const uint8_t *>(options) + placeField, sizeof requestedPlace);
    std::memcpy(archetype + modelField, options, sizeof requested);
    *answer = static_cast<detail::VehicleAnswer>(queued);
    return 9;
}

void putVehicle(int32_t slot, uint32_t id) {
    const void *const type = archetype;
    Vehicles::set(slot, archetypeField, type);
    Vehicles::set(slot, kindField, EntityKind::Vehicle);
    Vehicles::set(slot, idField, id);
}

void openVehicles(const char *settings = nullptr) {
    test::start(settings);
    ModelRequest::use();
    ModelLoaded::use();
    ModelRelease::use();
    IntoVehicle::use();
    PedVehicle::use();
    Keep::use();
    KeepEngine::use();
    StartEngine::use();
    OnGround::use();
    SetVelocity::use();
    LastVehicle::use();
    Vehicles::use(EntityKind::Vehicle);
    test::put(addresses::vehicleCreate, create);
    test::put(addresses::vehicleDelete, +[](uintptr_t object) { deleted = object; });
    test::put(values::entityArchetype, archetypeField);
    test::put(values::entityKind, kindField);
    test::put(values::entityForward, 0x50);
    test::put(values::entityId, idField);
    test::put(values::archetypeModel, modelField);
    ModelLoaded::result = 1;
    requests = 0;
    deleted = 0;
    putVehicle(0, 100); /* another one is there already */
    test::openMenu();
    CHECK(test::choose("Vehicles Menu"));
}

/* The game takes some frames to make it. */
void waitForVehicle(uint32_t id, int32_t slot = spawned) {
    test::frames(5);
    putVehicle(slot, id);
    test::frames(3);
}

/* What the player sits in. */
void sitIn(int32_t slot) {
    PedVehicle::result = Vehicles::handle(slot).lo;
}

/* On the page with all groups. */
void spawnFirst(VehicleKind kind) {
    const CatalogGroup &group = groupOf(kind);
    CHECK(test::choose(labelOf(group).c_str()));
    CHECK(test::choose(group.entries[0].name));
}

} // namespace

TEST(putsThePlayerInANewVehicle) {
    openVehicles();
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(requested, groupOf(VehicleKind::Coupe).entries[0].id);
    CHECK_EQUAL(IntoVehicle::count, 1);
    CHECK_EQUAL(IntoVehicle::args[0].u, fake::player.lo);
    CHECK_EQUAL(IntoVehicle::args[2].u, Vehicles::handle(spawned).lo);
}

TEST(saysWhenAVehicleDoesNotLoad) {
    openVehicles();
    ModelLoaded::result = 0;
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    test::frames(310);
    CHECK_EQUAL(requests, 0);
    CHECK(test::game.help.find("did not load") != std::string::npos);
}

TEST(replacesThePreviousVehicle) {
    openVehicles();
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    waitForVehicle(101);
    CHECK_EQUAL(deleted, 0);

    sitIn(spawned); /* as they do when the next one comes */
    test::press(buttons::cross);
    waitForVehicle(102, next);
    CHECK_EQUAL(requests, 2);
    test::frames(60);
    CHECK_EQUAL(deleted, 0); /* the game does not allow it yet */
    sitIn(next);
    test::frames(6);
    CHECK_EQUAL(deleted, Vehicles::object(spawned));
    deleted = 0;
    test::frames(60);
    CHECK_EQUAL(deleted, 0);
}

TEST(waitsUntilThePlayerIsOutOfThePreviousVehicle) {
    openVehicles("spawn_inside=0\n");
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    waitForVehicle(101);
    sitIn(spawned);
    test::press(buttons::cross);
    waitForVehicle(102, next);
    test::frames(100);
    CHECK_EQUAL(deleted, 0);
    PedVehicle::result = 0;
    test::frames(10);
    CHECK_EQUAL(deleted, 0); /* they still climb out */
    test::frames(40);
    CHECK_EQUAL(deleted, Vehicles::object(spawned));
}

TEST(keepsThePreviousVehicleWhenTold) {
    openVehicles("delete_previous=0\n");
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    waitForVehicle(101);
    sitIn(spawned);
    test::press(buttons::cross);
    waitForVehicle(102, next);
    sitIn(next);
    test::frames(60);
    CHECK_EQUAL(deleted, 0);
}

TEST(startsAircraftInTheAir) {
    openVehicles();
    CHECK(test::choose("Spawn Options Menu"));
    CHECK(test::choose("Aircraft spawn in the air"));
    test::press(buttons::circle);
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Plane);
    waitForVehicle(101);
    CHECK_EQUAL(OnGround::count, 0);
    CHECK_EQUAL(StartEngine::count, 1);
    CHECK_EQUAL(SetVelocity::count, 1);
}

TEST(spawnsASavedCar) {
    openVehicles("garage_bank=2\ngarage_slot=3\ngarage12=000005000001\n");
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage Menu"));
    CHECK(test::choose("Spawn saved car"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, 0x100000005);

    CHECK(test::choose("Clear this slot"));
    CHECK(test::choose("Clear this slot")); /* the first time only asks */
    CHECK(test::choose("Spawn saved car"));
    CHECK_EQUAL(test::game.help, "This slot is empty.");
    CHECK_EQUAL(requests, 1);
}

TEST(bringsThePersonalVehicleAfterARestart) {
    using AddMark = test::Recorded<menu::natives::markAddFor>;
    openVehicles("personal_vehicle=000005000001\n");
    AddMark::use();
    AddMark::result = 7;
    test::putRest(needs<personalNeeds, Vehicle::partNeeds, natives::entityMove>);
    CHECK(test::choose("Personal vehicle"));
    CHECK(test::choose("Bring my personal vehicle"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, 0x100000005);
    CHECK_EQUAL(IntoVehicle::count, 0);
    CHECK_EQUAL(AddMark::count, 1);
    CHECK_EQUAL(AddMark::args[1].u, Vehicles::handle(spawned).lo);
    CHECK(test::choose("Bring my personal vehicle")); /* it is there now */
    test::frames(5);
    CHECK_EQUAL(requests, 1);

    CHECK(test::choose("Forget my personal vehicle"));
    CHECK(test::choose("Bring my personal vehicle"));
    CHECK_EQUAL(test::game.help, "You have no personal vehicle.");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("personal_vehicle=\n") != std::string::npos);
}

TEST(leavesThePlayerOutOfATrailer) {
    openVehicles();
    CHECK(test::choose("Towing"));
    CHECK(test::choose("Spawn a trailer"));
    CHECK(test::choose(groupOf(VehicleKind::Trailer).entries[0].name));
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(ModelRelease::count, 1);
    CHECK_EQUAL(IntoVehicle::count, 0);
}

TEST(needsAVehicleToTow) {
    using Attach = test::Recorded<menu::natives::vehicleAttachTrailer>;
    using HasTrailer = test::Recorded<menu::natives::vehicleHasTrailer>;
    openVehicles();
    Attach::use();
    HasTrailer::use();
    CHECK(test::choose("Towing"));
    CHECK(test::choose("Attach nearest trailer"));
    CHECK_EQUAL(Attach::count, 0);
    CHECK_EQUAL(test::game.help, "Get into a vehicle first.");
}

TEST(spawnsAboveTheGround) {
    openVehicles();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float ground = 28.5F;
            std::memcpy(context->args[3].p, &ground, sizeof ground);
            context->result[0].u = 1;
        });
    CHECK(test::choose("Spawn Vehicle"));
    spawnFirst(VehicleKind::Coupe);
    waitForVehicle(101);
    CHECK_EQUAL(requestedPlace.z, 29.5F);
}
