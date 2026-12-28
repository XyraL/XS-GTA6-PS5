#include "common/real_time.hpp"
#include "originals/originals.hpp"

using namespace ol;
using namespace originals;

namespace rideSwap {

bool isOn;
int32_t every;
const IntRange everyRange = {.min = 5, .max = 120, .step = 5, .initial = 20};

namespace {

float left; /* seconds */

VehicleModel randomCar() {
    constexpr VehicleKind kinds[] = {
        VehicleKind::Super, VehicleKind::Sports,  VehicleKind::Muscle, VehicleKind::Coupe,     VehicleKind::Sedan,
        VehicleKind::Suv,   VehicleKind::OffRoad, VehicleKind::Pickup, VehicleKind::Motorcycle,
    };
    const List<const VehicleInfo> cars = vehiclesOf(kinds[randomBelow(count(kinds))]);
    return cars.size() > 0 ? cars[randomBelow(cars.size())].model : VehicleModel::None;
}

/* A mission fails without its vehicle. Those that the menu made look the same to the game. */
bool isNeeded(const Vehicle &vehicle) {
    if (!vehicle.isFromMission()) {
        return false;
    }
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Entity &made : madeEntities()) {
        if (made == vehicle) {
            return false;
        }
    }
    return true;
}

/* The player moves over from the old one to the new one, which takes the game a moment. */
struct Move {
    Vehicle fresh;
    Vehicle old;
    int32_t frames = 0;
};
Move move;

/* The old one goes first, so that the two do not hit each other. */
void takePlace(const Vehicle &fresh, const Vehicle &old) {
    constexpr Vec3 above = {.z = 0.4F};
    const Vec3 place = old.position();
    const Vec3 velocity = old.velocity();
    if (!old.remove()) {
        return; /* the game took it away already */
    }
    fresh.setPosition(place + above);
    fresh.startEngine();
    fresh.setVelocity(velocity);
}

void finishMove() {
    constexpr int32_t patience = 60; /* frames */
    if (!move.fresh.handle()) {
        return;
    }
    const bool isInside = Player::current().vehicle() == move.fresh;
    if (isInside) {
        takePlace(move.fresh, move.old);
    } else if (++move.frames < patience) {
        return;
    }
    move = {};
}

void made(const Vehicle &fresh, VehicleResult /*result*/) {
    const Player player = Player::current();
    const Vehicle old = player.vehicle();
    if (!fresh) {
        return; /* the next one may load */
    }
    if (!old) { /* they got out in the meantime */
        fresh.remove();
        return;
    }
    player.enter(fresh);
    move = {.fresh = fresh, .old = old};
}

void frame() {
    static RealTime realTime;
    const float passed = realTime.passed();
    finishMove();
    if (!isOn) {
        return;
    }
    if (!Player::current().vehicle()) {
        left = static_cast<float>(every);
        showLine("RIDE SWAP", gold, "   Get in a vehicle");
        return;
    }
    left -= passed;
    if (left <= 0.0F) {
        swapNow();
        left = static_cast<float>(every);
    }
    constexpr float soon = 5.0F;
    if (left < soon) {
        char rest[24];
        TextWriter(rest).append("   ", static_cast<int32_t>(left) + 1);
        showLine("NEW RIDE", gold, rest);
    }
}

constexpr Setting settings[] = {
    {"ride_swap_every", every, everyRange},
};

} // namespace

void restart() {
    left = static_cast<float>(every);
}

void swapNow() {
    constexpr Vec3 above = {.z = 5.0F};
    const Vehicle old = Player::current().vehicle();
    if (!old || !isRoadVehicle(old)) {
        return;
    }
    if (isNeeded(old)) {
        showHelp("Ride Swap leaves the vehicles of missions alone.");
        return;
    }
    const Vec3 place = old.position() + above;
    requestVehicle({.model = randomCar(), .position = place, .forward = old.forward(), .inTheAir = true}, made);
}

} // namespace rideSwap

const Feature rideSwapFeature = {.settings = rideSwap::settings, .frame = rideSwap::frame};
