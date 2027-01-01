#include "bodyguard/ride_fight.hpp"

#include "common/fight.hpp"

using namespace ol;

bool isGunSeat(const Vehicle &vehicle, int32_t seat) {
    return menu::natives::vehicleGunSeat.isKnown() && menu::natives::vehicleGunSeat.call<bool>(vehicle, seat);
}

/* The attack is the order that everybody gets on foot. */
bool RideFight::isPossible(Way way, bool hasGunSeat) {
    switch (way) {
    case Way::DriveBy:
        return menu::natives::pedDriveBy.isKnown();
    case Way::VehicleGun:
        return hasGunSeat && menu::natives::pedVehicleShoot.isKnown();
    case Way::Attack:
        break;
    }
    return true;
}

RideFight::Way RideFight::nextWay(Way way, bool hasGunSeat) {
    constexpr int32_t ways = 3;
    for (int32_t i = 1; i <= ways; i++) {
        const auto next = static_cast<Way>((static_cast<int32_t>(way) + i) % ways);
        if (isPossible(next, hasGunSeat)) {
            return next;
        }
    }
    return way;
}

bool RideFight::isBusy(const Rider &rider) {
    constexpr uint32_t patience = 90; /* frames */
    constexpr uint32_t longPatience = 240;
    const uint32_t age = tickNumber() - rider.givenAt;
    if (age < patience || (rider.hasShot && tickNumber() - rider.shotAt < patience)) {
        return true;
    }
    const bool isAiming = menu::natives::pedDrivingBy.isKnown() && menu::natives::pedDrivingBy.call<bool>(rider.guard);
    return age < longPatience && (isAiming || isFighting(rider.guard, rider.target));
}

void RideFight::order(Rider &rider) {
    constexpr float reach = 120.0F; /* metres */
    constexpr float beside = 8.0F;
    constexpr int32_t accuracy = 60;
    constexpr uint32_t withoutBreak = 0xc6ee6b4c; /* how the shots follow each other */
    rider.givenAt = tickNumber();
    switch (rider.way) {
    case Way::DriveBy:
        menu::natives::pedDriveBy.call(rider.guard, rider.target, Handle{}, Vec3{}, reach, accuracy, 1, withoutBreak);
        break;
    case Way::VehicleGun:
        menu::natives::pedVehicleShoot.call(rider.guard, rider.target, beside);
        break;
    case Way::Attack:
        rider.guard.attack(rider.target);
        break;
    }
}

void RideFight::attack(const Person &guard, const Person &target) {
    const bool hasGunSeat =
        menu::natives::pedSeat.isKnown() && isGunSeat(guard.vehicle(), menu::natives::pedSeat.call<int32_t>(guard));
    for (Rider &rider : riders_) {
        if (rider.guard != guard) {
            continue;
        }
        if (rider.target != target) {
            rider.target = target; /* the order that worked will work again */
        } else if (isBusy(rider)) {
            return;
        } else {
            rider.way = nextWay(rider.way, hasGunSeat);
            rider.hasShot = false;
        }
        order(rider);
        return;
    }
    const Way first = hasGunSeat ? Way::VehicleGun : Way::DriveBy;
    Rider rider = {
        .guard = guard,
        .target = target,
        .way = isPossible(first, hasGunSeat) ? first : nextWay(first, hasGunSeat),
    };
    if (riders_.add(rider)) {
        order(riders_[riders_.size() - 1]);
    }
}

void RideFight::watch() {
    for (int32_t i = riders_.size() - 1; i >= 0; i--) {
        Rider &rider = riders_[i];
        if (!rider.guard) {
            riders_.remove(i);
        } else if (menu::natives::pedShooting.isKnown() && menu::natives::pedShooting.call<bool>(rider.guard)) {
            rider.hasShot = true;
            rider.shotAt = tickNumber();
        }
    }
}

bool RideFight::forget(const Person &guard) {
    for (int32_t i = riders_.size() - 1; i >= 0; i--) {
        if (riders_[i].guard == guard) {
            riders_.remove(i);
            return true;
        }
    }
    return false;
}
