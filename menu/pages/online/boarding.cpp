#include "online/boarding.hpp"

#include "online/axes.hpp"
#include "online/cars.hpp"

using namespace ol;

namespace lan {

namespace {

constexpr uint32_t button = buttons::triangle;
constexpr float reach = 12.0F; /* metres, a bit more than the game's own */

Vehicle boarded;
uint16_t boardedId;
int32_t boardedSeat;
uint32_t boardingSince;
bool isBoarding;
bool isHintShown;

/* Somebody else sits there, or is about to. */
bool isTaken(uint16_t id, int32_t seat) {
    const online::View &view = online::view();
    for (int32_t i = 0; i < count(view.players); i++) {
        const online::PlayerNow &now = view.players[i];
        if (i != online::status().me && now.isHere && now.hasState && now.state.vehicle == id &&
            now.state.seat == seat) {
            return true;
        }
    }
    return false;
}

/* The vehicle that the game would take, as it is the nearest one. */
Vehicle nearestVehicle(const Player &player) {
    static Vehicle nearest;
    static Vec3 from;
    static float best;
    nearest = {};
    from = player.position();
    best = reach;
    eachNear(EntityKind::Vehicle, reach, [](const Entity &entity) {
        const float away = entity.position().distance(from);
        if (away < best) {
            best = away;
            nearest = Vehicle(entity.handle());
        }
    });
    return nearest;
}

void start(const Player &player, const Vehicle &vehicle, uint16_t id) {
    constexpr int32_t noLimit = -1;
    constexpr float pace = 2.0F;
    constexpr int32_t normally = 1;
    constexpr float leaving = 2.0F; /* metres per second */
    const int32_t seat = freeSeat(vehicle, id);
    if (seat == seats::driver) {
        showHelp("All seats are taken.");
        return;
    }
    if (!menu::natives::pedEnterVehicle.isKnown() || vehicle.speed() > leaving) {
        player.enter(vehicle, seat);
        return;
    }
    menu::natives::pedEnterVehicle.call(player, vehicle, noLimit, seat, pace, normally);
    boarded = vehicle;
    boardedId = id;
    boardedSeat = seat;
    boardingSince = tickNumber();
    isBoarding = true;
}

/* On the way to the door. */
void board(const Player &player) {
    constexpr uint32_t patience = 150; /* ticks */
    constexpr uint32_t letGo = 15;     /* who runs there still holds the stick */
    constexpr int32_t moved = 60;
    constexpr float leaving = 2.0F;
    const uint32_t passed = tickNumber() - boardingSince;
    const Stick stick = padInput().leftStick;
    const bool isMoving = stick.x > moved || stick.x < -moved || stick.y > moved || stick.y < -moved;
    hideFromGame(button);
    if (player.vehicle() || !player.isAlive() || cars.find(boardedId) != boarded) {
        isBoarding = false;
        return;
    }
    if (passed > letGo && (isMoving || padInput().isPressed(button))) { /* changed their mind */
        player.stop();
        isBoarding = false;
        return;
    }
    if (passed <= patience && boarded.speed() <= leaving) {
        return;
    }
    isBoarding = false;
    player.stop();
    const int32_t seat = isTaken(boardedId, boardedSeat) || !boarded.isSeatFree(boardedSeat)
                             ? freeSeat(boarded, boardedId)
                             : boardedSeat;
    if (player.distanceTo(boarded) < reach && seat != seats::driver) {
        player.enter(boarded, seat);
    }
}

} // namespace

int32_t freeSeat(const Vehicle &vehicle, uint16_t id) {
    for (int32_t seat = seats::passenger; seat < vehicle.insideSeatCount() - 1; seat++) {
        if (vehicle.isSeatFree(seat) && !isTaken(id, seat)) {
            return seat;
        }
    }
    return seats::driver;
}

void updateBoarding(const Player &player) {
    if (!areKnown(needs<nearbyNeeds, Vehicle::seatNeeds, Person::enterNeeds>)) {
        return;
    }
    if (isBoarding) {
        board(player);
        return;
    }
    if (player.vehicle() || !player.isAlive()) {
        return;
    }
    const Vehicle vehicle = nearestVehicle(player);
    const uint16_t id = cars.idOf(vehicle);
    if (id == XL_NO_VEHICLE || !isTaken(id, seats::driver)) {
        return;
    }
    hideFromGame(button);
    if (!isHintShown) {
        isHintShown = showHelp("Press Triangle to get in with them.");
    }
    if (padInput().isPressed(button)) {
        start(player, vehicle, id);
    }
}

void forgetBoarding() {
    boarded = {};
    isBoarding = false;
    isHintShown = false;
}

} // namespace lan
