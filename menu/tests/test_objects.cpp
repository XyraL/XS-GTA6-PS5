#include "check.hpp"
#include "core/spawn_abi.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstring>

/* Placing objects. */

using namespace ol;

namespace {

using ModelLoaded = test::Recorded<natives::modelLoaded>;
using Scale = test::Recorded<menu::natives::objectScale>;
using Things = test::FakeEntities<3>;

constexpr size_t archetypeField = 0x20;
constexpr size_t placeField = 0x70;
constexpr size_t cellField = 0x7c;
constexpr size_t idField = 0x9c;
constexpr size_t modelField = 0x60;
constexpr size_t modelInProp = 0x60; /* in the options for a new one */
constexpr size_t placeInProp = 0x40;

alignas(8) uint8_t archetypes[3][0x80];
int32_t made;
const uint32_t objectQueue[8] = {0, 0, 0, 0, 0, 0, 0, 4};
const void *queuePointer = objectQueue;

int32_t createObject(uintptr_t /*queue*/, const detail::PropOptions *request, const void *, const void *, void *,
                     detail::PropUnusedOptions) {
    const auto *options = reinterpret_cast<const uint8_t *>(request);
    const void *const archetype = archetypes[made];
    float place[3];
    std::memcpy(place, options + placeInProp, sizeof place);
    std::memcpy(archetypes[made] + modelField, options + modelInProp, sizeof(uint64_t));
    Things::set(made, archetypeField, archetype);
    Things::set(made, fake::kindField, EntityKind::Object);
    Things::set(made, idField, 100 + made);
    Things::set(made, placeField, place);
    made++;
    return 0;
}

void openSpooner() {
    test::start();
    ModelLoaded::use();
    Scale::use();
    Things::use(EntityKind::Object);
    test::put(addresses::objectCreate, createObject);
    test::put(addresses::objectQueue, &queuePointer);
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 1; });
    test::put(values::entityArchetype, archetypeField);
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityForward, fake::forwardField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::put(values::entityId, idField);
    test::put(values::archetypeModel, modelField);
    test::putRest(needs<propNeeds, menu::natives::entityHold, natives::entityKeep>);
    ModelLoaded::result = 1;
    made = 0;
    test::openMenu();
    CHECK(test::choose("People & Objects Menu"));
    CHECK(test::choose("Object Spooner Menu"));
}

void place() {
    constexpr int32_t enoughFrames = 40;
    CHECK(test::choose("Spawn objects"));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::frames(enoughFrames);
    test::press(buttons::circle);
    test::press(buttons::circle);
}

float lastScale() {
    float scale;
    std::memcpy(&scale, &Scale::args[2], sizeof scale);
    return scale;
}

} // namespace

TEST(resizesTheLastObjectAndTheNextOnes) {
    openSpooner();
    place();
    CHECK_EQUAL(made, 1);
    CHECK_EQUAL(Scale::count, 0); /* the normal size */

    CHECK(test::select("Object size (%)"));
    test::press(buttons::padRight);
    CHECK_EQUAL(Scale::count, 1);
    CHECK_EQUAL(Scale::args[0].u, Things::handle(0).lo);
    CHECK_EQUAL(lastScale(), 1.1F);

    place();
    CHECK_EQUAL(made, 2);
    CHECK_EQUAL(Scale::count, 2);
    CHECK_EQUAL(Scale::args[0].u, Things::handle(1).lo);
}
