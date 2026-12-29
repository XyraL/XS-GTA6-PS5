#include "common/fixed_list.hpp"
#include "common/people.hpp"
#include "originals/originals.hpp"
#include "xyral/powers.hpp"

using namespace ol;

namespace stopTime {

bool isOn;
int32_t radius;
constexpr IntRange radiusRange = {.min = 50, .max = 250, .step = 25, .initial = 150};

namespace {

/* What stands still, and what it did before. */
struct Stopped {
    Entity entity;
    Vec3 velocity;
};

FixedList<Stopped, 256> stopped;

bool isStopped(const Entity &entity) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Stopped &each : stopped) {
        if (each.entity == entity) {
            return true;
        }
    }
    return false;
}

void hold(const Entity &entity) {
    menu::natives::entityHold.call(entity, true);
    entity.setVelocity({});
}

/* Those who sit in something stop with it. */
void stopPerson(const Entity &entity) {
    const Person person = entity.asPerson();
    if (!person.isAlive() || !person.isOut() || isStopped(entity)) {
        return;
    }
    if (stopped.add({.entity = entity, .velocity = entity.velocity()})) {
        menu::natives::pedIgnoreEvents.call(person, true);
        if (person.isStreetLife()) {
            person.stop(); /* the others have something to do in a mission, and go on with it afterwards */
        }
        hold(entity);
    }
}

void stopVehicle(const Entity &vehicle) {
    if (!vehicle.asVehicle()) {
        return;
    }
    if (isStopped(vehicle)) {
        hold(vehicle);
    } else if (stopped.add({.entity = vehicle, .velocity = vehicle.velocity()})) {
        hold(vehicle);
    }
}

void letGo(const Stopped &one) {
    if (!one.entity) {
        return;
    }
    menu::natives::entityHold.call(one.entity, false);
    if (const Person person = one.entity.asPerson()) {
        menu::natives::pedIgnoreEvents.call(person, false);
        if (person.isStreetLife()) {
            walkAround(person);
        }
    } else {
        one.entity.setVelocity(one.velocity);
    }
}

void forgetGone() {
    for (int32_t i = stopped.size() - 1; i >= 0; i--) {
        if (!stopped[i].entity) {
            stopped.remove(i);
        }
    }
}

/* Who gets into a car that stands still drives it. */
void freeOwn() {
    const Vehicle own = Player::current().vehicle();
    for (int32_t i = stopped.size() - 1; own && i >= 0; i--) {
        if (stopped[i].entity == own) {
            menu::natives::entityHold.call(own, false);
            stopped.remove(i);
        }
    }
}

void frame() {
    constexpr uint32_t framesBetween = 5;
    if (!isOn) {
        for (const Stopped &each : stopped) {
            letGo(each);
        }
        stopped.clear();
        return;
    }
    freeOwn();
    if (frameNumber() % framesBetween == 0) {
        forgetGone();
        const auto reach = static_cast<float>(radius);
        eachNear(EntityKind::Vehicle, reach, stopVehicle);
        eachNear(EntityKind::Person, reach, stopPerson);
    }
}

constexpr Setting settings[] = {
    {"stop_time_radius", radius, radiusRange},
};

} // namespace

} // namespace stopTime

const Feature stopTimeFeature = {
    .settings = stopTime::settings,
    .init = [] { stopTime::stopped.clear(); },
    .frame = stopTime::frame,
};
