#include "bodyguard/leavers.hpp"

#include "common/fight.hpp"
#include "common/people.hpp"
#include "weapon/carried.hpp"

using namespace ol;

namespace {

/* A weapon that was given to them a moment ago may still arrive, so this has to happen again and again. */
void disarm(const Person &person) {
    keepLoyal(person);
    makePeaceful(person);
    takeWeapons(person);
}

void sendOff(const Person &person) {
    disarm(person);
    if (menu::natives::pedWander.isKnown()) {
        walkAround(person);
    }
}

} // namespace

void Leavers::add(const Leaver &leaver) {
    for (int32_t i = leavers_.size() - 1; i >= 0; i--) {
        if (leavers_[i].person == leaver.person) {
            leavers_.remove(i);
        }
    }
    if (leavers_.isFull()) {
        leavers_[0].person.remove();
        leavers_.remove(0);
    }
    leavers_.add(leaver);
}

void Leavers::letGo(const Person &person) {
    if (!person) {
        return;
    }
    person.setInvincible(false);
    sendOff(person);
    add({.person = person});
}

bool Leavers::remove(const Person &person) {
    if (!person) {
        return false;
    }
    person.remove();
    if (person) {
        add({.person = person, .isDeleted = true});
    }
    return true;
}

void Leavers::update() {
    constexpr uint32_t checkFrames = 30;
    constexpr int32_t mostTries = 5;
    constexpr float farAway = 120.0F; /* metres */
    if (leavers_.isEmpty() || !isTick(checkFrames)) {
        return;
    }
    const Player player = Player::current();
    for (int32_t i = leavers_.size() - 1; i >= 0; i--) {
        Leaver &leaver = leavers_[i];
        if (!leaver.person || (!leaver.isDeleted && !leaver.person.isAlive())) {
            leavers_.remove(i);
        } else if (leaver.isDeleted && leaver.tries < mostTries) {
            leaver.tries++;
            leaver.person.remove();
        } else if (leaver.isDeleted) {
            leaver.isDeleted = false; /* the game keeps them, so they walk off at least */
            leaver.person.setInvincible(false);
            sendOff(leaver.person);
        } else if (leaver.person.distanceTo(player) > farAway) {
            leaver.person.remove();
        } else if (isFighting(leaver.person, player)) {
            winBack(leaver.person, player, false);
            sendOff(leaver.person);
        } else {
            disarm(leaver.person);
        }
    }
}
