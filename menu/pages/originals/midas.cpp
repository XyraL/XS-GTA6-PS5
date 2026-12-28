#include "originals/originals.hpp"
#include "vehicle/tuning.hpp"

using namespace ol;
using namespace originals;

namespace midas {

bool isOn;
bool nearToo;
int32_t metal;
const char *const metalNames[] = {"Gold", "Silver", "Bronze", "Hot pink", "Purple", "Blue", "Black", nullptr};

namespace {

/* The ones that were touched already. The oldest make room for new ones. */
Vehicle touched[64];
int32_t nextPlace;

bool wasTouched(const Vehicle &vehicle) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Vehicle &each : touched) {
        if (each == vehicle) {
            return true;
        }
    }
    return false;
}

/* Returns false when there was nothing to do. */
bool touch(const Vehicle &vehicle) {
    if (!vehicle || wasTouched(vehicle)) {
        return false;
    }
    paintChrome(vehicle, metalNames[metal]);
    touched[nextPlace] = vehicle;
    nextPlace = (nextPlace + 1) % count(touched);
    return true;
}

/* One in each call, as every part is some work for the game. */
void touchOneNearby(float radius) {
    static bool isDone;
    isDone = false;
    eachNear(EntityKind::Vehicle, radius, [](const Entity &entity) { isDone = isDone || touch(entity.asVehicle()); });
}

void frame() {
    constexpr uint32_t everyFrames = 12;
    constexpr float radius = 25.0F; /* metres */
    if (!isOn || frameNumber() % everyFrames != 0) {
        return;
    }
    touch(Player::current().vehicle());
    if (nearToo) {
        touchOneNearby(radius);
    }
}

constexpr Setting settings[] = {
    {"midas_touch", isOn, false},
    {"midas_near", nearToo, false},
    {"midas_metal", metal, metalNames, 0},
};

} // namespace

void forget() {
    for (Vehicle &each : touched) {
        each = {};
    }
}

void touchNearby() {
    constexpr float radius = 40.0F; /* metres */
    eachNear(EntityKind::Vehicle, radius, [](const Entity &entity) { touch(entity.asVehicle()); });
}

} // namespace midas

const Feature midasFeature = {.settings = midas::settings, .frame = midas::frame};
