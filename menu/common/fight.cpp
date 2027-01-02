#include "common/fight.hpp"

using namespace ol;

namespace {

/* What the game keeps about a group, or 0. */
uintptr_t findGroup(PersonGroup name) {
    constexpr uint32_t mostGroups = 300;
    struct Pair {
        PersonGroup name;
        uintptr_t group;
    };
    const uintptr_t groups = menu::addresses::personGroups.get();
    const uintptr_t pairs = memory::readPointer(groups);
    const uint32_t count = pairs ? memory::read<uint16_t>(groups + 8) : 0;
    for (uint32_t i = 0; i < count && i < mostGroups; i++) {
        const auto pair = memory::read<Pair>(pairs + (i * sizeof(Pair)));
        if (pair.name == name) {
            return memory::isReadable(pair.group, 1) ? pair.group : 0;
        }
    }
    return 0;
}

void setCombatFlags(const Person &person, List<const uint8_t> flags, bool on) {
    for (const uint8_t flag : flags) {
        menu::natives::pedCombatFlag.call(person, flag, on);
    }
}

} // namespace

PersonGroup groupOf(const Person &person) {
    return menu::natives::pedGroup.call<PersonGroup>(person);
}

PersonGroup sideOfPlayer() {
    const PersonGroup group = groupOf(Player::current());
    switch (group) {
    case PersonGroup::None:
    case PersonGroup::Police: /* they turn against a wanted player */
    case PersonGroup::HatesPlayer:
    case PersonGroup::Zombies:
        return PersonGroup::Player;
    default:
        return group;
    }
}

void setGroup(const Person &person, PersonGroup group) {
    natives::pedSetGroup.call(person, group, 0);
}

bool isEnemy(const Person &person) {
    const PersonGroup group = groupOf(person);
    return (group == PersonGroup::Zombies || group == PersonGroup::HatesPlayer) && person.isAlive();
}

bool isFighting(const Person &person, const Person &opponent) {
    return (menu::natives::pedInCombat.call<uint32_t>(person, opponent) & 1U) != 0;
}

bool isFriend(const Person &person) {
    constexpr uint32_t mostOpinions = 300;
    constexpr uint8_t respect = 1;
    constexpr uint8_t like = 2;
    const PersonGroup name = groupOf(person);
    if (name == PersonGroup::Player) {
        return true;
    }
    const uintptr_t group = findGroup(name);
    const uintptr_t player = findGroup(PersonGroup::Player);
    if (!group || !player) {
        return false;
    }
    const auto index = memory::read<uint16_t>(player + menu::values::groupIndex.get());
    if (index >= mostOpinions) {
        return false;
    }
    const auto opinion = memory::read<uint8_t>(group + menu::values::groupOpinions.get() + index);
    return opinion == respect || opinion == like;
}

void makeBrave(const Person &person) {
    constexpr uint8_t braveFlags[] = {6, 7, 16, 17, 23, 36, 43, 102};
    constexpr uint8_t carefulFlags[] = {138, 143, 154};
    constexpr int32_t professional = 2;
    setCombatFlags(person, braveFlags, true);
    setCombatFlags(person, carefulFlags, false);
    menu::natives::pedCombatSkill.call(person, professional);
    menu::natives::pedIgnoreEvents.call(person, true);
}

void keepLoyal(const Person &person) {
    const PersonGroup side = sideOfPlayer();
    if (groupOf(person) != side) {
        setGroup(person, side);
    }
    if (menu::natives::pedSetHomeGroup.isKnown()) {
        menu::natives::pedSetHomeGroup.call(person, side);
    }
    menu::natives::pedIgnoreEvents.call(person, true); /* other features and the game end it */
    if (menu::natives::pedLawRole.isKnown()) {
        menu::natives::pedLawRole.call(person, 0);
    }
    if (menu::natives::entityHurtByGroup.isKnown()) {
        menu::natives::entityHurtByGroup.call(person, false, side);
    }
    if (menu::natives::pedDamageToPlayer.isKnown()) {
        menu::natives::pedDamageToPlayer.call(person, 0.0F);
    }
}

void winBack(const Person &person, const Person &opponent, bool keepsTask) {
    if (!keepsTask && !person.vehicle() && menu::natives::pedStopNow.isKnown()) {
        menu::natives::pedStopNow.call(person, false, false);
    } else if (!keepsTask) {
        person.stop();
    }
    if (menu::natives::pedForgetTarget.isKnown()) {
        menu::natives::pedForgetTarget.call(person, opponent);
    }
    if (menu::natives::entityForgetHurt.isKnown()) {
        menu::natives::entityForgetHurt.call(person);
    }
    keepLoyal(person);
}

void makePeaceful(const Person &person) {
    constexpr uint8_t fighterFlags[] = {6, 7, 16, 17, 23, 36, 43, 61, 102, 127};
    constexpr uint8_t alwaysFlee[] = {8};
    constexpr int32_t poor = 0;
    setCombatFlags(person, fighterFlags, false);
    setCombatFlags(person, alwaysFlee, true);
    menu::natives::pedCombatSkill.call(person, poor);
    menu::natives::pedIgnoreEvents.call(person, true);
    if (menu::natives::entityHurtByGroup.isKnown()) {
        menu::natives::entityHurtByGroup.call(person, true, sideOfPlayer());
    }
}

void trainFriend(const Person &person, bool stays) {
    constexpr uint8_t shootFromVehicle = 61;
    constexpr uint8_t shootFromBoat = 127;
    constexpr uint8_t ignoreShotsOfFriends = 50;
    constexpr uint8_t waitForFriendsInTheWay = 113;
    constexpr uint8_t ignoreBullets = 38; /* or a shot of the player nearby startles them */
    constexpr uint8_t ignoreEntries = 42;
    constexpr uint8_t lookForShooters = 25;
    constexpr uint8_t fightFlags[] = {shootFromVehicle,       shootFromBoat, ignoreShotsOfFriends,
                                      waitForFriendsInTheWay, ignoreBullets, ignoreEntries};
    constexpr uint8_t otherFlags[] = {8, 13, 22, lookForShooters, 64, 65, 122}; /* to flee and to arrest */
    constexpr uint8_t chaseFlags[] = {16, 17};
    constexpr int32_t defend = 1;
    constexpr int32_t goAhead = 2;
    setCombatFlags(person, fightFlags, true);
    setCombatFlags(person, otherFlags, false);
    setCombatFlags(person, chaseFlags, !stays);
    if (menu::natives::pedCombatMovement.isKnown()) {
        menu::natives::pedCombatMovement.call(person, stays ? defend : goAhead);
    }
}

void killEntity(const Entity &entity) {
    if (entity.health() <= 0) {
        return;
    }
    if (const Vehicle vehicle = entity.asVehicle()) {
        vehicle.explode();
    } else if (const Person person = entity.asPerson()) {
        person.kill();
    }
}
