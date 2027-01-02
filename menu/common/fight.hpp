#pragma once

#include "ol/ol.hpp"

/* Making other people fight. */

/* Who somebody belongs to decides whom they like. */
enum class PersonGroup : uint32_t {
    None = 0,
    Player = 0x6f0783f5,
    Police = 0xa49e591c,
    HatesPlayer = 0x4bad542c,
    Zombies = 0x00f2bfe2,
};

PersonGroup groupOf(const ol::Person &person);

/* The group for friends of the player: their own, which is another one in the body of somebody else. */
PersonGroup sideOfPlayer();

void setGroup(const ol::Person &person, PersonGroup group);

/* Whether they were made to attack the player. */
bool isEnemy(const ol::Person &person);

/* Whether somebody fights somebody else right now, with a gun or with their fists. */
bool isFighting(const ol::Person &person, const ol::Person &opponent);

/* Whether they are on the side of the player. */
bool isFriend(const ol::Person &person);

/* Lets them fight anybody instead of running away. */
void makeBrave(const ol::Person &person);

/* Puts somebody on the side of the player, and keeps them there: neither the police nor their own people command them,
 * nobody on this side can hurt them, and their shots do nothing to the player. Call it often, as the game puts them
 * back now and then. */
void keepLoyal(const ol::Person &person);

/* After the game has turned a friend around: they drop that fight, and forget whom they had it with. Somebody who keeps
 * their task goes on with what they do besides, such as driving. */
void winBack(const ol::Person &person, const ol::Person &opponent, bool keepsTask);

/* Ends what makeBrave and trainFriend did. They take no notice of a fight or a shot, and can be hurt again. */
void makePeaceful(const ol::Person &person);

/* Makes a friend fight well: also out of a vehicle, without shooting through the player. Whoever stays shoots from
 * where they stand. The others go after the enemies. */
void trainFriend(const ol::Person &person, bool stays);

/* Kills a person or blows up a vehicle. */
void killEntity(const ol::Entity &entity);

inline constexpr auto fightNeeds =
    ol::listOf<menu::natives::pedGroup, ol::natives::pedSetGroup, menu::natives::pedCombatFlag,
               menu::natives::pedCombatSkill, menu::natives::pedIgnoreEvents, ol::natives::pedAttack,
               ol::natives::pedStopTasks>;
inline constexpr auto attackerNeeds = ol::listOf<menu::natives::pedInCombat>;
inline constexpr auto friendNeeds = ol::listOf<menu::natives::pedGroup, menu::addresses::personGroups>;
