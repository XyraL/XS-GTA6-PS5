#include "online/puppet.hpp"

#include "animations/clip.hpp"
#include "animations/clips.hpp"
#include "common/bullet.hpp"
#include "common/fight.hpp"
#include "online/cars.hpp"
#include "online/shots.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace lan {

namespace {

constexpr auto bareHands = static_cast<Weapon>(0xa2719263);
constexpr uint32_t oneByOne = 0xc6ee6b4c; /* how the shots follow each other */
constexpr int32_t whole = 100;            /* percent */

bool has(const xl_player_state &state, int32_t flag) {
    return (state.flags & flag) != 0;
}

/* Of two counters that start again at 0 after 255. */
int32_t passed(uint8_t from, uint8_t to) {
    return static_cast<uint8_t>(to - from);
}

float turnBetween(float from, float to) {
    const float turn = withinTurn(to - from);
    return turn > pi ? turn - fullTurn : turn;
}

Pace paceFor(float speed) {
    constexpr float running = 2.3F; /* metres per second */
    constexpr float sprinting = 5.2F;
    if (speed < running) {
        return Pace::Walk;
    }
    return speed < sprinting ? Pace::Run : Pace::Sprint;
}

/* Whether the body goes somewhere by itself, so that walking there makes no sense. */
bool isLoose(const xl_player_state &state) {
    return has(state, XL_SWIMMING | XL_FALLING | XL_CLIMBING | XL_PARACHUTE);
}

/* What they do to others in this game does not count: each player says themselves what they have hit. */
void makeHarmless(const Person &person) {
    constexpr int32_t damageKinds = 19;
    if (menu::natives::pedDamageToPlayer.isKnown()) {
        menu::natives::pedDamageToPlayer.call(person, 0.0F);
    }
    for (int32_t kind = 0; kind < damageKinds && menu::natives::pedDamageGiven.isKnown(); kind++) {
        menu::natives::pedDamageGiven.call(person, kind, 0.0F);
    }
}

/* What comes through the network can be anything, and the game must not look for a seat that is not there. */
bool canSit(const Vehicle &vehicle, int32_t seat) {
    constexpr int32_t usual = 2;
    const int32_t known = vehicle.seatCount(); /* or 0 */
    return seat >= seats::driver && seat < (known > 0 ? known : usual) + seats::driver && vehicle.isSeatFree(seat);
}

bool isInLists(uint32_t file) {
    for (const CatalogGroup &group : clipGroups) {
        for (const CatalogEntry &entry : group.entries) {
            if (Clip::of(entry).file == file) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

void Puppet::start(const Person &person) {
    *this = {};
    person_ = person;
    natives::entityKeep.call(person, true, 0);
    setGroup(person, PersonGroup::Player);
    menu::natives::pedIgnoreEvents.call(person, true);
    person.setStaysInSeat(true);
    person.setInvincible(true);
    isProtected_ = true;
    if (menu::natives::pedInfiniteClip.isKnown()) {
        menu::natives::pedInfiniteClip.call(person, true);
    }
    if (menu::natives::pedPulledOut.isKnown()) {
        menu::natives::pedPulledOut.call(person, false);
    }
    makeHarmless(person);
}

void Puppet::remove() {
    if (person_) {
        person_.remove();
    }
    *this = {};
}

void Puppet::stopOrders() {
    if (order_ != Order::None) {
        person_.stop();
        order_ = Order::None;
    }
}

/* --- Alive or not --- */

void Puppet::live(const xl_player_state &state) {
    constexpr uint32_t between = 60; /* frames between two attempts */
    const bool isProtected = !online::status().isPvp;
    if (isProtected != isProtected_) {
        person_.setInvincible(isProtected);
        isProtected_ = isProtected;
        health_ = 0;
    }
    if (has(state, XL_DEAD)) {
        if (person_.isAlive()) {
            person_.setInvincible(false);
            isProtected_ = false;
            person_.kill();
        }
        order_ = Order::None;
        health_ = 0;
    } else if (!person_.isAlive() && tickNumber() - revivedAt_ > between) {
        revivedAt_ = tickNumber();
        person_.revive();
        person_.setPosition(vectorOf(state.position));
        menu::natives::pedIgnoreEvents.call(person_, true);
        makeHarmless(person_);
        order_ = Order::None;
        weapon_ = Weapon::None;
        wanted_ = Weapon::None;
    }
}

int32_t Puppet::takeDamage(const Player &player) {
    if (!person_ || isProtected_ || !online::status().isPvp) {
        health_ = 0;
        return 0;
    }
    const int32_t health = person_.health();
    const int32_t before = health_;
    const int32_t most = person_.maxHealth();
    health_ = health;
    if (before <= 0 || health >= before || most <= 0) {
        return 0;
    }
    bool isOurs = false;
    if (areKnown(needs<menu::natives::entityHurtBy, menu::natives::entityForgetHurt>)) {
        isOurs = (menu::natives::entityHurtBy.call<uint32_t>(person_, player, true, true) & 1U) != 0;
        menu::natives::entityForgetHurt.call(person_);
    } else {
        constexpr float armLength = 3.0F;
        const Input &input = padInput();
        const bool isShot = isPlayerShooting() || input.isHeld(buttons::r2);
        isOurs = isShot || person_.distanceTo(player) < armLength;
    }
    if (health > 0) { /* dead ones come back by themselves, when the other player still lives */
        person_.setHealth(most);
        health_ = most;
    }
    if (!isOurs) {
        return 0;
    }
    return health <= 0 ? whole : clamp(((before - health) * whole + most - 1) / most, 1, whole);
}

/* --- What they have in their hands --- */

void Puppet::hold(Weapon weapon) {
    const Inventory inventory = person_.inventory();
    if (!areKnown(needs<Inventory::weaponNeeds>)) {
        return;
    }
    if (arming_.isDone()) {
        weapon_ = Weapon::None;
    }
    if (weapon == weapon_ || (weapon == wanted_ && wanted_ != Weapon::None && !inventory.hasWeapon(weapon))) {
        return; /* it is there, or on its way, or the game does not give it */
    }
    if (weapon == Weapon::None) {
        inventory.equip(bareHands);
        weapon_ = weapon;
        wanted_ = weapon;
    } else if (inventory.hasWeapon(weapon)) {
        inventory.equip(weapon);
        weapon_ = weapon;
        wanted_ = weapon;
        order_ = Order::None;
    } else {
        wanted_ = weapon;
        if (!menu::addresses::weaponFind.isKnown() || canFire(weapon)) {
            arming_.give(person_, weapon);
        }
    }
}

void Puppet::countShots(const xl_player_state &state) {
    constexpr int32_t most = 4;
    if (isCounting_) {
        shotsDue_ = clamp(shotsDue_ + clamp(passed(shots_, state.shots), 0, most), 0, most);
        if (jumps_ != state.jumps && menu::natives::pedJump.isKnown() && state.vehicle == XL_NO_VEHICLE) {
            menu::natives::pedJump.call(person_, true);
            jumpedAt_ = tickNumber();
            order_ = Order::None;
        }
    }
    shots_ = state.shots;
    jumps_ = state.jumps;
    isCounting_ = true;
}

/* --- In a vehicle --- */

/* Returns false when they are on foot. */
bool Puppet::ride(const xl_player_state &state) {
    constexpr uint32_t between = 20; /* frames between two attempts */
    if (state.vehicle == XL_NO_VEHICLE) {
        return false;
    }
    const Vehicle vehicle = cars.find(state.vehicle);
    const bool isIn = vehicle && person_.vehicle() == vehicle;
    const bool isInSeat = isIn && menu::natives::pedSeat.call<int32_t>(person_) == state.seat;
    if (!isInSeat && vehicle && canSit(vehicle, state.seat) && tickNumber() - seatedAt_ > between) {
        seatedAt_ = tickNumber();
        person_.enter(vehicle, state.seat);
        person_.setStaysInSeat(true);
        order_ = Order::None;
    }
    /* Until the vehicle is here, or while somebody else has the seat, there is nothing to show. */
    const bool shouldHide = !isIn;
    if (shouldHide != isHidden_) {
        person_.setVisible(!shouldHide);
        isHidden_ = shouldHide;
    }
    if (shouldHide && isTick(between)) {
        constexpr Vec3 above = {.z = 2.5F};
        person_.setPosition(vectorOf(state.position) + above);
    }
    return true;
}

void Puppet::stepOut(const xl_player_state &state) {
    if (isHidden_) {
        person_.setVisible(true);
        isHidden_ = false;
        place(state);
    }
    if (person_.vehicle()) {
        person_.stop();
        place(state);
    }
}

/* --- On foot --- */

void Puppet::place(const xl_player_state &state) {
    person_.setPosition(vectorOf(state.position));
    menu::natives::entitySetHeading.call(person_, state.heading / degree);
    person_.setVelocity(vectorOf(state.velocity));
    order_ = Order::None;
    lateSince_ = 0;
}

/* Turns them a bit more in each frame. */
void Puppet::face(float heading) const {
    constexpr float fastest = 9.0F; /* radians per second */
    constexpr float closeEnough = 0.03F;
    const Vec3 forward = person_.forward();
    const float now = headingOf(forward.x, forward.y);
    const float turn = turnBetween(now, heading);
    const float most = fastest * frameSeconds();
    if (turn > closeEnough || turn < -closeEnough) {
        menu::natives::entitySetHeading.call(person_, withinTurn(now + clamp(turn, -most, most)) / degree);
    }
}

void Puppet::walk(const xl_player_state &state) {
    constexpr uint32_t soonest = 8; /* frames between two orders */
    constexpr uint32_t latest = 30;
    constexpr float ahead = 2.0F;     /* seconds */
    constexpr float nearest = 3.5F;   /* metres */
    constexpr float nearly = 0.7F;    /* seconds until they are there */
    constexpr float straight = 0.97F; /* the cosine of 14 degrees */
    const Vec3 place = vectorOf(state.position);
    const Vec3 velocity = vectorOf(state.velocity).horizontal();
    const float speed = velocity.length();
    const Vec3 way = (place - person_.position()).horizontal();
    const float reach = speed * ahead > nearest ? speed * ahead : nearest;
    const Vec3 goal = place + (velocity.normalized() * reach);
    const Vec3 rest = (goal_ - person_.position()).horizontal();
    const Pace pace = paceFor(speed);
    const uint32_t since = tickNumber() - orderedAt_;
    /* Each order begins the walk again, so there are only as many as it takes. */
    const bool isAstray = rest.length() < speed * nearly || rest.normalized().dot(velocity.normalized()) < straight;
    const bool isOther = order_ != Order::Walk || pace != pace_ || isAstray;
    if (order_ != Order::Walk || (isOther && since >= soonest) || since >= latest) {
        person_.walkTo(goal, pace);
        order_ = Order::Walk;
        pace_ = pace;
        goal_ = goal;
        orderedAt_ = tickNumber();
    }
    if (menu::natives::pedMoveRate.isKnown()) {
        constexpr float slowest = 0.8F;
        constexpr float fastest = 1.25F;
        const float late = speed > 0.0F ? way.dot(velocity.normalized()) / speed : 0.0F;
        menu::natives::pedMoveRate.call(person_, clamp(1.0F + (late * 0.5F), slowest, fastest));
    }
    push(velocity, way);
    face(state.heading);
}

/* In each frame, and not only when they are off: a push now and then looks like a skip. The legs belong to the order.
 */
void Puppet::push(const Vec3 &velocity, const Vec3 &way) {
    constexpr float gain = 4.0F;   /* of the way that is left, in a second */
    constexpr float quick = 15.0F; /* the same of its speed */
    const Vec3 now = person_.velocity();
    if (tickNumber() - pushedAt_ > 1) {
        push_ = now.horizontal();
    }
    push_ = push_ + ((velocity + (way * gain) - push_) * clamp(frameSeconds() * quick, 0.0F, 1.0F));
    pushedAt_ = tickNumber();
    person_.setVelocity({.x = push_.x, .y = push_.y, .z = now.z});
}

void Puppet::stand(const xl_player_state &state) {
    constexpr float closeBy = 0.6F; /* metres */
    constexpr float there = 0.06F;
    constexpr uint32_t between = 30;
    constexpr int32_t untilStopped = -1;
    const Vec3 place = vectorOf(state.position);
    const Vec3 way = (place - person_.position()).horizontal();
    if (way.length() > closeBy) {
        if (order_ != Order::Walk || tickNumber() - orderedAt_ > between) {
            person_.walkTo(place, Pace::Walk);
            order_ = Order::Walk;
            pace_ = Pace::Walk;
            goal_ = place;
            orderedAt_ = tickNumber();
        }
        return;
    }
    stopOrders();
    if (way.length() > there) {
        push({}, way);
    }
    face(state.heading);
    const bool isCrouching = has(state, XL_CROUCHING);
    if (isCrouching != isCrouching_ && menu::natives::pedDuck.isKnown()) {
        isCrouching_ = isCrouching;
        if (isCrouching) {
            menu::natives::pedDuck.call(person_, untilStopped);
        } else {
            person_.stop();
        }
    }
}

/* The game aims while somebody walks somewhere, also when they do not get there. */
void Puppet::aim(const xl_player_state &state) {
    constexpr uint32_t soonest = 8; /* frames between two orders */
    constexpr uint32_t latest = 90;
    constexpr float moving = 0.5F; /* metres per second */
    constexpr float ahead = 4.0F;  /* metres */
    constexpr float closeEnough = 0.5F;
    constexpr float turned = 0.05F; /* radians, roughly */
    constexpr float missed = 2.0F;
    const Vec3 at = vectorOf(state.aim);
    const Vec3 here = person_.position();
    const Vec3 velocity = vectorOf(state.velocity).horizontal();
    const float speed = velocity.length();
    const Vec3 gaze = (at - here).horizontal().normalized();
    const bool isMoving = speed > moving;
    const Vec3 goal = vectorOf(state.position) + (isMoving ? velocity.normalized() * ahead : gaze * ahead);
    const float pace = isMoving ? static_cast<float>(static_cast<uint8_t>(paceFor(speed))) : 0.0F;
    const uint32_t since = tickNumber() - orderedAt_;
    const float distance = at.distance(here);
    const bool isElsewhere = aimedAt_.distance(at) > turned * distance || goal_.distance(goal) > missed;
    const bool isFirst = order_ != Order::Aim;
    if (isFirst || (isElsewhere && since >= soonest) || since >= latest) {
        menu::natives::pedWalkAiming.call(person_, goal, at, pace, closeEnough, 0, 0, oneByOne, Handle{});
        orderedAt_ = tickNumber();
        order_ = Order::Aim;
        goal_ = goal;
        aimedAt_ = at;
    }
    const Vec3 way = (vectorOf(state.position) - here).horizontal();
    constexpr float there = 0.06F;
    if (isMoving || way.length() > there) {
        push(velocity, way);
    }
}

/* The game does not let somebody shoot just because they aim, so the bullets come from here. */
void Puppet::shoot(const xl_player_state &state) {
    constexpr float apart = 0.05F; /* seconds between two shots */
    pause_ = pause_ > 0.0F ? pause_ - frameSeconds() : 0.0F;
    if (shotsDue_ == 0 || pause_ > 0.0F || isHidden_) {
        return;
    }
    shotsDue_--;
    pause_ = apart;
    showShot(person_, static_cast<Weapon>(state.weapon), vectorOf(state.aim));
}

void Puppet::moveOnFoot(const xl_player_state &state) {
    constexpr float tooFar = 5.0F; /* metres */
    constexpr float tooHigh = 2.2F;
    constexpr float notThere = 1.6F;
    constexpr uint32_t longest = 60; /* frames */
    constexpr uint32_t jump = 25;
    constexpr float moving = 0.3F; /* metres per second */
    const Vec3 way = vectorOf(state.position) - person_.position();
    const float away = way.horizontalLength();
    const float high = way.z > 0.0F ? way.z : -way.z;
    if (away <= notThere) {
        lateSince_ = 0;
    } else if (lateSince_ == 0) {
        lateSince_ = tickNumber();
    }
    if (away > tooFar || high > tooHigh) {
        place(state);
        return;
    }
    if (lateSince_ != 0 && tickNumber() - lateSince_ > longest) {
        /* Something is in the way. They go through it, but not at once. */
        constexpr float quick = 7.0F; /* of the way that is left, in a second */
        person_.setPosition(person_.position() + (way * clamp(frameSeconds() * quick, 0.0F, 1.0F)));
    }
    if (isLoose(state) || tickNumber() - jumpedAt_ < jump) {
        constexpr float gain = 4.0F;
        order_ = isLoose(state) ? Order::None : order_;
        person_.setVelocity(vectorOf(state.velocity) + (way * gain));
        face(state.heading);
        return;
    }
    const bool isArmed = weapon_ != Weapon::None;
    if (has(state, XL_AIMING | XL_SHOOTING) && isArmed && menu::natives::pedWalkAiming.isKnown()) {
        aim(state);
        return;
    }
    if (order_ == Order::Aim) {
        stopOrders();
    }
    if (vectorOf(state.velocity).horizontalLength() > moving) {
        isCrouching_ = false;
        walk(state);
    } else {
        stand(state);
    }
}

/* --- Animations --- */

void Puppet::animate(const xl_animation &animation) {
    if (!person_) {
        return;
    }
    if (isPlaying_) {
        person_.stop();
        order_ = Order::None;
    }
    isPlaying_ = false;
    animation_ = isInLists(animation.file) ? animation : xl_animation{};
    animatedAt_ = tickNumber();
}

void Puppet::playAnimation(const xl_player_state &state) {
    constexpr float moving = 0.8F;    /* metres per second */
    constexpr uint32_t longest = 300; /* frames for the file */
    if (animation_.file == 0) {
        return;
    }
    if (isPlaying_) {
        const bool isOver = state.vehicle != XL_NO_VEHICLE || has(state, XL_DEAD | XL_AIMING | XL_SHOOTING) ||
                            vectorOf(state.velocity).horizontalLength() > moving;
        if (isOver) {
            animate({});
        }
        return;
    }
    if (!areKnown(needs<clipNeeds>) || tickNumber() - animatedAt_ > longest) {
        animation_ = {};
    } else if ((menu::natives::animationLoaded.call<uint32_t>(animation_.file) & 1U) == 0) {
        menu::natives::animationLoad.call(animation_.file);
    } else {
        constexpr float blendSeconds = 0.25F;
        stopOrders();
        Clip{.file = animation_.file, .name = animation_.clip}.play(person_, blendSeconds, animation_.is_loop != 0);
        isPlaying_ = true;
        orderedAt_ = tickNumber();
    }
}

/* --- What players do with each other --- */

void Puppet::followCuffs(bool isCuffed) {
    if (isCuffed != isCuffed_ && menu::natives::pedHandcuffs.isKnown()) {
        menu::natives::pedHandcuffs.call(person_, isCuffed, false);
        isCuffed_ = isCuffed;
    }
}

/* Returns whether they stand there with their hands up. */
bool Puppet::holdHands(const xl_player_state &state, bool isUp) {
    constexpr float moving = 0.8F;  /* metres per second */
    constexpr float closeBy = 1.0F; /* metres */
    constexpr int32_t untilStopped = -1;
    const bool isStanding = vectorOf(state.velocity).horizontalLength() < moving &&
                            (vectorOf(state.position) - person_.position()).horizontalLength() < closeBy;
    if (!isUp || !isStanding || !menu::natives::pedHandsUp.isKnown()) {
        if (hasHandsUp_) {
            hasHandsUp_ = false;
            person_.stop();
            order_ = Order::None;
        }
        return false;
    }
    if (!hasHandsUp_) {
        stopOrders();
        menu::natives::pedHandsUp.call(person_, untilStopped, Handle{}, untilStopped, 0);
        hasHandsUp_ = true;
    }
    face(state.heading);
    return true;
}

void Puppet::update(const xl_player_state &state, const Role &role) {
    if (!person_) {
        return;
    }
    live(state);
    if (has(state, XL_DEAD) || !person_.isAlive()) {
        isCounting_ = false;
        shotsDue_ = 0;
        isCuffed_ = false;
        hasHandsUp_ = false;
        return;
    }
    followCuffs(role.isCuffed);
    hold(static_cast<Weapon>(state.weapon));
    countShots(state);
    if (ride(state)) {
        shoot(state);
        return;
    }
    stepOut(state);
    if (holdHands(state, role.hasHandsUp)) {
        return;
    }
    playAnimation(state);
    if (!isPlaying_) {
        moveOnFoot(state);
        shoot(state);
    }
}

} // namespace lan
