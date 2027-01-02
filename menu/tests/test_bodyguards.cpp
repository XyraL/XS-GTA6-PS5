#include "check.hpp"
#include "core/outfit_abi.hpp"
#include "fake_gun.hpp"
#include "fake_street.hpp"
#include "groups.hpp"

#include "animations/people.hpp"
#include "bodyguard/followers.hpp"
#include "bodyguard/lookalike.hpp"
#include "common/fight.hpp"
#include "common/parts_abi.hpp"
#include "self/outfits.hpp"

#include <cstring>
#include <map>
#include <set>
#include <utility>

/* Whom the bodyguards attack, and what they wear and carry. */

using namespace ol;

namespace {

using Street = FakeStreet;

std::map<uint64_t, PersonGroup> groups;
std::set<std::pair<uint64_t, uint64_t>> fights; /* who fights whom, by themselves */

/* Those who are told to attack somebody fight them from then on. */
struct Attack {
    static inline int32_t count;
    static inline uint64_t guard;
    static inline uint64_t target;
    static inline bool isObeyed;
    static inline std::map<uint64_t, uint64_t> targets;

    static void use() {
        count = 0;
        test::put(natives::pedAttack, run);
    }

  private:
    static void run(NativeContext *context) {
        count++;
        guard = context->args[0].u;
        target = context->args[2].u;
        targets[guard] = target;
    }
};

void answerFight(NativeContext *context) {
    const uint64_t person = context->args[0].u;
    const uint64_t opponent = context->args[2].u;
    const auto order = Attack::targets.find(person);
    const bool isTold = Attack::isObeyed && order != Attack::targets.end() && order->second == opponent;
    context->result[0].u = isTold || fights.contains({person, opponent}) ? 1 : 0;
}

void letFight(const Person &person, const Person &opponent) {
    fights.insert({person.handle().lo, opponent.handle().lo});
}

void answerGroup(NativeContext *context) {
    context->result[0].u = static_cast<uint32_t>(groups[context->args[0].u]);
}

/* A street with one bodyguard, and somebody of this group. */
Person meet(PersonGroup group) {
    test::start();
    Street::use();
    groups.clear();
    fights.clear();
    Attack::targets.clear();
    Attack::isObeyed = true;
    test::put(menu::natives::pedInCombat, answerFight);
    Attack::use();
    static uintptr_t emptyGroupTable = 0;
    test::put(menu::addresses::personGroups, &emptyGroupTable);
    test::put(menu::natives::pedGroup, answerGroup);
    test::putRest(needs<personNeeds, fightNeeds, friendNeeds, Followers::needs, Vehicle::seatNeeds,
                        natives::pedAccuracy, natives::pedSetFlag>);
    test::openMenu();
    CHECK(test::choose("People & Objects Menu"));
    CHECK(test::choose("Bodyguard Menu"));
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    groups[Street::person(0).handle().lo] = PersonGroup::Player;
    const Person other = Street::addPerson();
    groups[other.handle().lo] = group;
    Street::Entities::listAs(EntityKind::Person);
    return other;
}

/* The player's crew, which people can join and leave. */
struct Crew {
    static inline uint64_t number; /* 0 while the game has taken it away */
    static inline std::set<uint64_t> members;
    static inline int32_t joins;

    /* The first guard is in it from the start. */
    static void use() {
        number = 1;
        members = {Street::person(0).handle().lo};
        joins = 0;
        test::put(
            natives::playerCrew, +[](NativeContext *context) {
                const uint64_t person = context->args[0].u;
                const bool isIn = person == Player::current().handle().lo || members.contains(person);
                context->result[0].u = isIn ? number : 0;
                context->result[1].u = 0;
            });
        test::put(
            natives::pedJoinCrew, +[](NativeContext *context) {
                members.insert(context->args[0].u);
                joins++;
            });
        test::put(natives::pedLeaveCrew, +[](NativeContext *context) { members.erase(context->args[0].u); });
    }
};

/* How often they were told to attack somebody within a moment. */
int32_t attacks() {
    Attack::use();
    test::frames(120);
    return Attack::count;
}

void nextChoice() {
    CHECK(test::select("They attack"));
    test::press(buttons::padRight);
}

void leave() {
    CHECK(test::choose("Manage guards"));
    CHECK(test::choose("Delete all bodyguards"));
    test::press(buttons::circle);
}

} // namespace

TEST(guardsAttackEnemiesOnce) {
    const Person enemy = meet(PersonGroup::HatesPlayer);
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::guard, Street::person(0).handle().lo);
    CHECK_EQUAL(Attack::target, enemy.handle().lo);
    leave();
}

TEST(aGuardWhoComesDuringTheFightAttacksToo) {
    const Person enemy = meet(PersonGroup::HatesPlayer);
    CHECK_EQUAL(attacks(), 1);
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    CHECK_EQUAL(attacks(), 1); /* the first one goes on */
    CHECK(Attack::guard != Street::person(0).handle().lo);
    CHECK_EQUAL(Attack::target, enemy.handle().lo);
    leave();
}

TEST(guardsLeaveTheCrewForAFight) {
    using Leave = test::Recorded<natives::pedLeaveCrew>;
    using Join = test::Recorded<natives::pedJoinCrew>;
    const Person enemy = meet(PersonGroup::HatesPlayer);
    test::Recorded<natives::playerCrew>::use();
    test::Recorded<natives::playerCrew>::result = 1;
    Leave::use();
    Join::use();
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Leave::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Join::count, 0);

    groups[enemy.handle().lo] = PersonGroup::None;
    test::frames(60);
    CHECK_EQUAL(Join::count, 1);
    CHECK_EQUAL(Join::args[0].u, Street::person(0).handle().lo);
    leave();
}

TEST(guardsAttackThePoliceOnlyWhenTold) {
    meet(PersonGroup::Police);
    CHECK_EQUAL(attacks(), 0);
    nextChoice();
    CHECK_EQUAL(attacks(), 1);
    leave();
}

TEST(guardsAttackEverybodyButFriends) {
    const Person stranger = meet(PersonGroup::None);
    nextChoice();
    CHECK_EQUAL(attacks(), 0);
    nextChoice();
    CHECK_EQUAL(attacks(), 1);
    groups[stranger.handle().lo] = PersonGroup::Player;
    CHECK_EQUAL(attacks(), 0);

    nextChoice();
    groups[stranger.handle().lo] = PersonGroup::HatesPlayer;
    CHECK_EQUAL(attacks(), 0);
    leave();
}

/* A guard who fights somebody else than the player's enemies, such as a cop or somebody on the street. */
TEST(guardsDefendThePlayerAgainstAnybody) {
    const Person stranger = meet(PersonGroup::None);
    CHECK_EQUAL(attacks(), 0);
    letFight(stranger, Player::current());
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, stranger.handle().lo);
    leave();

    const Person cop = meet(PersonGroup::Police);
    CHECK_EQUAL(attacks(), 0);
    letFight(cop, Player::current());
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, cop.handle().lo);
    leave();
}

TEST(guardsDefendThemselves) {
    const Person stranger = meet(PersonGroup::None);
    letFight(stranger, Street::person(0));
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, stranger.handle().lo);
    leave();
}

TEST(guardsLeaveFriendsAlone) {
    const Person partner = meet(PersonGroup::Player);
    letFight(partner, Street::person(0));
    CHECK_EQUAL(attacks(), 0);
    leave();
}

TEST(anAttackerWhoRunsIsStillAFoeForAMoment) {
    using Join = test::Recorded<natives::pedJoinCrew>;
    const Person stranger = meet(PersonGroup::None);
    test::Recorded<natives::playerCrew>::use();
    test::Recorded<natives::playerCrew>::result = 1;
    Join::use();
    letFight(stranger, Player::current());
    CHECK_EQUAL(attacks(), 1);
    fights.clear();
    CHECK_EQUAL(attacks(), 0); /* the same order still counts */
    CHECK_EQUAL(Join::count, 0);
    test::frames(200);
    CHECK_EQUAL(Join::count, 1); /* it is over */
    leave();
}

TEST(aGuardWhoStopsGetsTheOrderAgain) {
    const Person enemy = meet(PersonGroup::HatesPlayer);
    Attack::isObeyed = false;
    test::frames(150);
    CHECK_EQUAL(Attack::count, 2);
    CHECK_EQUAL(Attack::target, enemy.handle().lo);

    Attack::isObeyed = true;
    test::frames(120);
    CHECK_EQUAL(attacks(), 0);
    leave();
}

/* Somebody on a roof, for example. They stood there until another one came. */
TEST(aGuardWhoCannotGetAtAFoeFollowsAgain) {
    meet(PersonGroup::HatesPlayer);
    Crew::use();
    Attack::isObeyed = false;
    test::frames(150);
    CHECK_EQUAL(Attack::count, 2);
    Crew::joins = 0;
    test::frames(150);
    CHECK_EQUAL(Attack::count, 2);
    CHECK_EQUAL(Crew::joins, 1);

    const Person other = Street::addPerson();
    groups[other.handle().lo] = PersonGroup::HatesPlayer;
    Attack::isObeyed = true;
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, other.handle().lo);
    leave();
}

TEST(aGuardWithNobodyToShootComesAlongWhenThePlayerWalksOn) {
    constexpr Vec3 away = {.x = 20.0F};
    meet(PersonGroup::HatesPlayer);
    Crew::use();
    Attack::isObeyed = false;
    test::frames(40);
    CHECK_EQUAL(Attack::count, 1);
    Crew::joins = 0;
    Street::place(0, fake::playerPosition + away);
    test::frames(120);
    CHECK_EQUAL(Attack::count, 1);
    CHECK(Crew::joins >= 1);
    leave();
}

TEST(anAttackEndsWithTheFight) {
    const Person enemy = meet(PersonGroup::HatesPlayer);
    Crew::use();
    CHECK_EQUAL(attacks(), 1);
    Street::StopTasks::use();
    groups[enemy.handle().lo] = PersonGroup::None;
    test::frames(60);
    CHECK_EQUAL(Street::StopTasks::count, 1);
    CHECK_EQUAL(Street::StopTasks::args[0].u, Street::person(0).handle().lo);
    leave();
}

TEST(aGuardInTheCarStaysThereAfterTheFight) {
    const Person enemy = meet(PersonGroup::HatesPlayer);
    Crew::use();
    const Vehicle car = Street::addCar();
    Street::sit(Player::current(), car, seats::driver);
    Street::sit(Street::person(0), car, seats::passenger);
    CHECK_EQUAL(attacks(), 1);
    Street::StopTasks::use();
    groups[enemy.handle().lo] = PersonGroup::None;
    test::frames(60);
    CHECK_EQUAL(Street::StopTasks::count, 0);
    CHECK_EQUAL(Crew::joins, 1);
    Street::getOut(Player::current());
    leave();
}

/* The police took the crew away when the last fight ended, so the only order to follow was lost. */
TEST(aGuardWithoutACrewRunsAfterThePlayer) {
    using Walk = test::Recorded<natives::pedWalkTo>;
    constexpr Vec3 away = {.x = 12.0F};
    meet(PersonGroup::None);
    Crew::use();
    Crew::number = 0;
    Crew::members.clear();
    Walk::use();
    Crew::joins = 0;
    test::frames(120);
    CHECK_EQUAL(Walk::count, 0); /* beside the player */
    Street::place(0, fake::playerPosition + away);
    test::frames(90);
    CHECK_EQUAL(Walk::count, 1);
    CHECK_EQUAL(Walk::args[0].u, Street::person(0).handle().lo);
    CHECK(Walk::argument<Vec3>(2).distance(fake::playerPosition) < 2.0F);
    CHECK_EQUAL(Crew::joins, 0);

    Crew::number = 1;
    Street::place(0, fake::playerPosition);
    test::frames(30);
    CHECK_EQUAL(Crew::joins, 1);
    CHECK(Crew::members.contains(Street::person(0).handle().lo));
    leave();
}

TEST(aGuardWhomTheCrewLostJoinsItAgain) {
    meet(PersonGroup::None);
    Crew::use();
    Crew::joins = 0;
    test::frames(120);
    CHECK_EQUAL(Crew::joins, 0);
    Crew::members.clear();
    test::frames(30);
    CHECK_EQUAL(Crew::joins, 1);
    leave();
}

TEST(aGuardInTheCrewWhoStandsFarAwayIsCalled) {
    using Walk = test::Recorded<natives::pedWalkTo>;
    constexpr Vec3 near = {.x = 7.0F};
    constexpr Vec3 away = {.x = 25.0F};
    meet(PersonGroup::None);
    Crew::use();
    Walk::use();
    Street::place(0, fake::playerPosition + near);
    test::frames(200);
    CHECK_EQUAL(Walk::count, 0);
    Street::place(0, fake::playerPosition + away);
    test::frames(80);
    CHECK_EQUAL(Walk::count, 1);
    leave();
}

TEST(aGuardWhoDancesMayGoOn) {
    using Walk = test::Recorded<natives::pedWalkTo>;
    constexpr Vec3 away = {.x = 25.0F};
    constexpr Vec3 farAway = {.x = 60.0F};
    meet(PersonGroup::None);
    Crew::use();
    Street::bringOut(0);
    animated::playOn = animated::target::guards;
    animated::choosePeople();
    CHECK(animated::isPlaying(Street::person(0)));
    Walk::use();
    Street::place(0, fake::playerPosition + away);
    test::frames(200);
    CHECK_EQUAL(Walk::count, 0);
    Street::place(0, fake::playerPosition + farAway);
    test::frames(80);
    CHECK_EQUAL(Walk::count, 1);
    animated::forgetPeople();
    animated::playOn = animated::target::me;
    leave();
}

TEST(aGuardWhoIsLostComesToThePlayer) {
    using Move = test::Recorded<natives::entityMove>;
    constexpr Vec3 lost = {.x = 500.0F};
    meet(PersonGroup::None);
    Crew::use();
    Move::use();
    Street::place(0, fake::playerPosition + lost);
    test::frames(120);
    CHECK_EQUAL(Move::count, 0);
    test::frames(90);
    CHECK_EQUAL(Move::count, 1);
    CHECK_EQUAL(Move::args[0].u, Street::person(0).handle().lo);
    leave();
}

TEST(guardsSitInThePlayersCarAtOnce) {
    meet(PersonGroup::None);
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    const Person guards[] = {Street::person(0), Street::person(2)};
    const Vehicle car = Street::addCar();
    Street::sit(Player::current(), car, seats::driver);
    test::frames(30);
    CHECK(!guards[0].vehicle());
    Street::getOut(Player::current());
    test::frames(5);

    CHECK(test::choose("Get in my car at once"));
    Street::sit(Player::current(), car, seats::driver);
    test::frames(5);
    CHECK(Street::isIn(guards[0], car, seats::passenger));
    CHECK(Street::isIn(guards[1], car, seats::passenger + 1));

    Street::getOut(guards[0]); /* they are not pulled back in */
    test::frames(60);
    CHECK(!guards[0].vehicle());
    CHECK(test::choose("Get in my car at once"));
    Street::getOut(Player::current());
    Street::getOut(guards[1]);
    leave();
}

TEST(guardsShareTheEnemies) {
    constexpr Vec3 east = {.x = 15.0F};
    const Person west = meet(PersonGroup::HatesPlayer);
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    const Person guard = Street::person(2);
    const Person other = Street::addPerson(fake::playerPosition + east);
    groups[other.handle().lo] = PersonGroup::HatesPlayer;
    groups[guard.handle().lo] = PersonGroup::Player;
    Street::place(2, fake::playerPosition + east);
    Attack::targets.clear();
    attacks();
    CHECK_EQUAL(Attack::targets[Street::person(0).handle().lo], west.handle().lo);
    CHECK_EQUAL(Attack::targets[guard.handle().lo], other.handle().lo);
    leave();
}

TEST(aGuardInThePreviousCarGetsOutFirst) {
    meet(PersonGroup::None);
    Street::Entities::listAs(EntityKind::Vehicle);
    test::putRest(needs<vehicleNeeds>);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Vehicles Menu"));
    CHECK(test::choose("Spawn Vehicle"));
    CHECK(test::choose(labelOf(groupOf(VehicleKind::Coupe)).c_str()));
    const int32_t first = Street::next;
    test::press(buttons::cross);
    test::frames(10);
    const Vehicle old(Street::Entities::handle(first));
    const Person guard = Street::person(0);
    Street::sit(guard, old, seats::passenger);
    test::press(buttons::cross);
    test::frames(10);
    Street::Entities::listAs(EntityKind::Person);
    CHECK_EQUAL(Street::next, first + 2);
    test::frames(60);
    CHECK(!Street::isGone(old));
    Street::getOut(guard);
    test::frames(10);
    CHECK(Street::isGone(old));
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("People & Objects Menu"));
    CHECK(test::choose("Bodyguard Menu"));
    leave();
}

/* They were told to stop twice each second there, so they never came back. */
TEST(guardsWhoAreTooFarAwayAreCalledBackOnce) {
    using Join = test::Recorded<natives::pedJoinCrew>;
    constexpr Vec3 away = {.x = 100.0F};
    constexpr Vec3 almostBack = {.x = 50.0F};
    meet(PersonGroup::HatesPlayer);
    test::Recorded<natives::playerCrew>::use();
    test::Recorded<natives::playerCrew>::result = 1;
    CHECK_EQUAL(attacks(), 1);
    Street::place(0, fake::playerPosition + away);
    Street::StopTasks::use();
    Join::use();
    test::frames(35);
    CHECK_EQUAL(Attack::count, 1);
    CHECK_EQUAL(Street::StopTasks::count, 1);
    CHECK_EQUAL(Join::count, 1);
    Street::place(0, fake::playerPosition + almostBack);
    CHECK_EQUAL(attacks(), 0); /* first they come all the way */
    Street::place(0, fake::playerPosition);
    CHECK_EQUAL(attacks(), 1);
    leave();
}

/* --- Loyal, near, and in vehicles ------------------------------------------------------------- */

namespace {

constexpr int32_t gunSeat = 2;

void answerGunSeat(NativeContext *context) {
    context->result[0].u = context->args[2].i == gunSeat ? 1 : 0;
}

Person spawnAnother() {
    const int32_t slot = Street::next;
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    groups[Street::person(slot).handle().lo] = PersonGroup::Player;
    return Street::person(slot);
}

} // namespace

/* The game turns their models against a wanted player, whatever the menu does. */
TEST(thePoliceAreNoGuards) {
    meet(PersonGroup::None);
    const int32_t slot = Street::next;
    groups[Street::person(slot).handle().lo] = PersonGroup::Police;
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    CHECK_EQUAL(Street::next, slot + 1);
    CHECK(Street::isGone(Street::person(slot)));
    CHECK(!Street::isGone(Street::person(0)));
    leave();
}

TEST(guardsStayOnThePlayersSide) {
    using Group = test::Recorded<natives::pedSetGroup>;
    using Law = test::Recorded<menu::natives::pedLawRole>;
    using Hurt = test::Recorded<menu::natives::entityHurtByGroup>;
    using Damage = test::Recorded<menu::natives::pedDamageToPlayer>;
    meet(PersonGroup::HatesPlayer);
    attacks();
    Group::use();
    Law::use();
    Hurt::use();
    Damage::use();
    groups[Street::person(0).handle().lo] = PersonGroup::None; /* during the fight */
    test::frames(30);
    CHECK(Group::count >= 1);
    CHECK_EQUAL(Group::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Group::args[2].u, static_cast<uint64_t>(PersonGroup::Player));
    CHECK_EQUAL(Law::count, 1);
    CHECK_EQUAL(Law::args[2].u, 0U);
    CHECK_EQUAL(Hurt::args[2].u, 0U);
    CHECK_EQUAL(Hurt::args[3].u, static_cast<uint64_t>(PersonGroup::Player));
    CHECK_EQUAL(Damage::args[2].f, 0.0F);
    leave();
}

TEST(aGuardWhoTurnsIsStoppedAndThenSentAway) {
    meet(PersonGroup::None);
    const Person guard = Street::person(0);
    Street::StopTasks::use();
    letFight(guard, Player::current());
    test::frames(30);
    CHECK_EQUAL(Street::StopTasks::count, 1);
    CHECK_EQUAL(Street::StopTasks::args[0].u, guard.handle().lo);
    CHECK(!Street::isGone(guard));
    fights.clear();
    test::frames(300);
    CHECK(!Street::isGone(guard)); /* it happened once */
    letFight(guard, Player::current());
    test::frames(400);
    CHECK(Street::isGone(guard));
    test::press(buttons::circle);
}

namespace {

/* What the game does when somebody shoots, and what the menu does about it. */
struct Shots {
    using StopNow = test::Recorded<menu::natives::pedStopNow>;
    using ForgetTarget = test::Recorded<menu::natives::pedForgetTarget>;
    using ForgetHurt = test::Recorded<menu::natives::entityForgetHurt>;

    static inline std::set<uint64_t> shooters;
    static inline std::map<uint64_t, Handle> targets;

    static void use() {
        shooters.clear();
        targets.clear();
        StopNow::use();
        ForgetTarget::use();
        ForgetHurt::use();
        test::put(
            menu::natives::pedShooting,
            +[](NativeContext *context) { context->result[0].u = shooters.contains(context->args[0].u) ? 1 : 0; });
        test::put(
            menu::natives::pedTarget, +[](NativeContext *context) {
                const Handle target = targets[context->args[0].u];
                context->result[0].u = target.lo;
                context->result[1].u = target.hi;
            });
    }

    /* For one frame. */
    static void shoot(const Person &person) {
        shooters.insert(person.handle().lo);
        test::frame();
        shooters.clear();
    }

    static void aim(const Person &person, const Person &target) { targets[person.handle().lo] = target.handle(); }
};

/* What is set for a person, by the number of the flag. */
struct CombatFlags {
    static inline std::map<std::pair<uint64_t, uint64_t>, uint64_t> values;

    static void use() {
        values.clear();
        test::put(
            menu::natives::pedCombatFlag,
            +[](NativeContext *context) { values[{context->args[0].u, context->args[2].u}] = context->args[3].u; });
    }

    static bool isOn(const Person &person, uint64_t flag) { return values[{person.handle().lo, flag}] != 0; }
};

/* So that a guard counts as somebody who follows the player. */
void letThemBeFound() {
    test::put(menu::addresses::crewMember, +[](uint32_t /*id*/) -> uintptr_t { return 0; });
    test::put(menu::values::crewMemberCrew, 0x14);
    test::put(menu::values::crewMemberCrews, 0x18);
}

} // namespace

TEST(aGuardWhomAShotTurnsAroundIsTakenBackAtOnce) {
    using Ignore = test::Recorded<menu::natives::pedIgnoreEvents>;
    meet(PersonGroup::None);
    const Person guard = Street::person(0);
    const Player player = Player::current();
    Shots::use();
    Ignore::use();
    while (tickNumber() % 30 != 1) {
        test::frame();
    }
    Ignore::count = 0;
    Shots::shoot(player);
    CHECK_EQUAL(Ignore::count, 1); /* something else may have switched it off */
    CHECK_EQUAL(Ignore::args[0].u, guard.handle().lo);
    CHECK_EQUAL(Ignore::args[2].u, 1U);
    letFight(guard, player);
    test::frames(6);
    CHECK_EQUAL(Shots::StopNow::count, 1);
    CHECK_EQUAL(Shots::StopNow::args[0].u, guard.handle().lo);
    CHECK_EQUAL(Shots::ForgetTarget::args[0].u, guard.handle().lo);
    CHECK_EQUAL(Shots::ForgetTarget::args[2].u, player.handle().lo);
    CHECK_EQUAL(Shots::ForgetHurt::args[0].u, guard.handle().lo);
    fights.clear();
    test::frames(60);
    CHECK_EQUAL(Shots::StopNow::count, 1);
    CHECK(!Street::isGone(guard));
    leave();
}

TEST(aGuardWhoShootsAtThePlayerIsTakenBack) {
    const Person other = meet(PersonGroup::None);
    const Person guard = Street::person(0);
    const Player player = Player::current();
    Shots::use();
    Shots::shoot(player);
    Shots::aim(guard, player);
    test::frames(60);
    CHECK_EQUAL(Shots::StopNow::count, 0); /* whom they follow is a target too */
    Shots::shoot(guard);
    Shots::aim(guard, other);
    Shots::shoot(guard);
    Shots::aim(guard, player);
    Shots::shoot(guard);
    test::frames(30);
    CHECK_EQUAL(Shots::StopNow::count, 0); /* one shot may be a mistake */
    Shots::shoot(guard);
    test::frames(6);
    CHECK_EQUAL(Shots::StopNow::count, 1);
    test::frames(60);
    CHECK_EQUAL(Shots::StopNow::count, 1);
    leave();
}

TEST(aGuardInACarStaysThereWhenTheyAreTakenBack) {
    meet(PersonGroup::None);
    const Person guard = Street::person(0);
    Shots::use();
    Street::StopTasks::use();
    Street::sit(guard, Street::addCar(), seats::passenger);
    letFight(guard, Player::current());
    test::frames(30);
    CHECK_EQUAL(Shots::StopNow::count, 0); /* it throws them out */
    CHECK_EQUAL(Street::StopTasks::count, 1);
    CHECK_EQUAL(Shots::ForgetTarget::count, 1);
    fights.clear();
    leave();
}

TEST(turnsThatAreLongAgoDoNotCount) {
    meet(PersonGroup::None);
    const Person guard = Street::person(0);
    for (int32_t i = 0; i < 5; i++) {
        letFight(guard, Player::current());
        test::frames(30);
        fights.clear();
        test::frames(1800);
    }
    CHECK(!Street::isGone(guard));
    leave();
}

TEST(whoeverIsSentAwayIsNoFighterAnyMore) {
    constexpr uint64_t alwaysFight = 7;
    constexpr uint64_t alwaysFlee = 8;
    using Ignore = test::Recorded<menu::natives::pedIgnoreEvents>;
    using Skill = test::Recorded<menu::natives::pedCombatSkill>;
    using Wander = test::Recorded<menu::natives::pedWander>;
    CombatFlags::use();
    meet(PersonGroup::None);
    CombatFlags::use();
    const Person guard = spawnAnother();
    CHECK(CombatFlags::isOn(guard, alwaysFight));
    CHECK(!CombatFlags::isOn(guard, alwaysFlee));
    Shots::use();
    Ignore::use();
    Skill::use();
    Wander::use();
    letThemBeFound();
    CHECK(test::choose("Manage guards"));
    CHECK(test::choose("Send away"));
    CHECK_EQUAL(Wander::count, 2);
    CHECK(!CombatFlags::isOn(guard, alwaysFight));
    CHECK(CombatFlags::isOn(guard, alwaysFlee));
    CHECK_EQUAL(Skill::args[2].u, 0U);
    CHECK_EQUAL(Ignore::args[2].u, 1U);

    /* A shot next to them still turns one around. */
    Shots::shoot(Player::current());
    letFight(guard, Player::current());
    test::frames(31);
    CHECK_EQUAL(Shots::StopNow::count, 1);
    CHECK_EQUAL(Shots::StopNow::args[0].u, guard.handle().lo);
    CHECK_EQUAL(Wander::count, 3); /* and then they walk on */
    fights.clear();
    test::frames(60);
    CHECK(!Street::isGone(guard));
    CHECK_EQUAL(Shots::StopNow::count, 1);
    Street::place(2, fake::playerPosition + Vec3{.x = 130.0F});
    test::frames(31);
    CHECK(Street::isGone(guard));
    CHECK(!Street::isGone(Street::person(0)));
    test::press(buttons::circle);
}

TEST(whoeverIsSentAwayHasNoWeapon) {
    struct Item { /* as the game keeps it */
        uint8_t unknown1[0x38];
        const uint32_t *info;
        uint8_t unknown2[0x8];
        const void *type;
        uint8_t unknown3[0x8];
        uint32_t carrier;
        uint32_t owner;
    };
    constexpr uint32_t bagNumber = 7;
    static int32_t taken;
    static InventoryData bag;
    static const InventoryData *component[4];
    static const uintptr_t weaponType = 0;
    static const uint32_t info[] = {0, 0, static_cast<uint32_t>(Weapon::KloseK17), 0};
    static const Item item = {.info = info, .type = &weaponType, .carrier = bagNumber};
    static const Item *const items[] = {&item};
    meet(PersonGroup::None);
    letThemBeFound();
    taken = 0;
    bag.owner = bagNumber;
    bag.count = 1;
    bag.items = reinterpret_cast<uintptr_t>(items);
    component[3] = &bag;
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    test::put(menu::addresses::weaponItem, &weaponType);
    test::Recorded<menu::natives::inventoryPutAway>::use();
    test::Recorded<menu::natives::pedWander>::use();
    test::put(
        menu::natives::pedRemoveItem, +[](NativeContext *context) {
            CHECK_EQUAL(context->args[0].u, Street::person(0).handle().lo);
            taken++;
        });
    CHECK(test::choose("Manage guards"));
    CHECK(test::choose("Send away"));
    CHECK_EQUAL(taken, 1);
    test::frames(31);
    CHECK_EQUAL(taken, 2); /* one that was given to them may arrive late */
    CHECK_EQUAL(test::Recorded<menu::natives::inventoryPutAway>::count, 0);
    test::press(buttons::circle);
}

TEST(aGuardWhomTheGameKeepsIsDeletedAgain) {
    static int32_t tries;
    static uintptr_t kept;
    meet(PersonGroup::None);
    const Person guard = Street::person(0);
    tries = 0;
    kept = guard.object();
    test::put(addresses::entityDelete, +[](uintptr_t object) { tries += object == kept ? 1 : 0; });
    Shots::use();
    test::Recorded<menu::natives::pedWander>::use();
    CHECK(test::choose("Manage guards"));
    CHECK(test::choose("Delete this guard"));
    CHECK_EQUAL(tries, 1);
    test::frames(31);
    CHECK_EQUAL(tries, 2);
    CHECK(test::choose("Delete this guard"));
    CHECK_EQUAL(test::game.help, "There is no bodyguard with that number.");
    test::frames(300);
    CHECK_EQUAL(tries, 6);
    CHECK_EQUAL(test::Recorded<menu::natives::pedWander>::count, 1); /* at least they are harmless */
    test::press(buttons::circle);
}

TEST(theEnemyNextToThePlayerComesFirst) {
    constexpr Vec3 far = {.x = 30.0F};
    const Person near = meet(PersonGroup::None);
    const Person other = Street::addPerson(fake::playerPosition + far);
    Street::place(0, fake::playerPosition + far);
    test::select("Guards who stay beside me");
    test::press(buttons::padLeft);
    groups[other.handle().lo] = PersonGroup::HatesPlayer;
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, other.handle().lo);
    groups[near.handle().lo] = PersonGroup::HatesPlayer; /* somebody attacks the player behind their back */
    CHECK_EQUAL(attacks(), 1);
    CHECK_EQUAL(Attack::target, near.handle().lo);
    CHECK_EQUAL(attacks(), 0);
    leave();
}

TEST(oneGuardStaysBesideThePlayer) {
    using Flag = test::Recorded<menu::natives::pedCombatMovement>;
    constexpr Vec3 away = {.x = 20.0F};
    meet(PersonGroup::HatesPlayer);
    const Person other = spawnAnother();
    attacks();
    Street::StopTasks::use();
    Street::place(0, fake::playerPosition + away);
    Street::place(2, fake::playerPosition + away);
    test::frames(35);
    CHECK_EQUAL(Street::StopTasks::count, 1); /* the other one may go further */
    CHECK_EQUAL(Street::StopTasks::args[0].u, Street::person(0).handle().lo);

    Flag::use();
    CHECK(test::select("Guards who stay beside me"));
    test::press(buttons::padRight);
    test::frames(35);
    CHECK_EQUAL(Flag::count, 1);
    CHECK_EQUAL(Flag::args[0].u, other.handle().lo);
    CHECK_EQUAL(Flag::args[2].i, 1);
    test::press(buttons::padLeft);
    leave();
}

TEST(guardsShootOutOfTheCarUntilItWorks) {
    using DriveBy = test::Recorded<menu::natives::pedDriveBy>;
    using Shooting = test::Recorded<menu::natives::pedShooting>;
    const Person enemy = meet(PersonGroup::HatesPlayer);
    Crew::use();
    DriveBy::use();
    Shooting::use();
    Attack::isObeyed = false;
    const Vehicle car = Street::addCar();
    Street::sit(Player::current(), car, seats::driver);
    Street::sit(Street::person(0), car, seats::passenger);
    Attack::use();
    test::frames(60);
    CHECK_EQUAL(DriveBy::count, 1);
    CHECK_EQUAL(DriveBy::args[0].u, Street::person(0).handle().lo);
    CHECK_EQUAL(DriveBy::args[2].u, enemy.handle().lo);
    CHECK_EQUAL(Attack::count, 0);
    test::frames(90);
    CHECK_EQUAL(Attack::count, 1); /* the first order did nothing */
    test::frames(90);
    CHECK_EQUAL(DriveBy::count, 2);
    Shooting::result = 1;
    test::frames(300);
    CHECK_EQUAL(DriveBy::count, 2); /* now it works */
    CHECK_EQUAL(Attack::count, 1);

    const Person next = Street::addPerson();
    groups[next.handle().lo] = PersonGroup::HatesPlayer;
    groups[enemy.handle().lo] = PersonGroup::None;
    test::frames(45);
    CHECK_EQUAL(DriveBy::count, 3);
    CHECK_EQUAL(DriveBy::args[2].u, next.handle().lo);

    Attack::isObeyed = true;
    Shooting::result = 0;
    Street::getOut(Player::current());
    test::frames(180);
    CHECK(!Street::person(0).vehicle());
    CHECK_EQUAL(Attack::count, 2);
    leave();
}

TEST(aGuardTakesTheGunOfTheVehicle) {
    meet(PersonGroup::None);
    const Person guards[] = {Street::person(0), spawnAnother()};
    test::put(menu::natives::vehicleGunSeat, answerGunSeat);
    const Vehicle car = Street::addCar();
    Street::sit(Player::current(), car, seats::driver);
    Street::sit(guards[0], car, seats::passenger); /* where the game put them */
    Street::sit(guards[1], car, seats::passenger + 1);
    test::frames(35);
    CHECK(Street::isIn(guards[0], car, gunSeat));
    CHECK(Street::isIn(guards[1], car, seats::passenger + 1));
    Street::getOut(guards[0]);
    Street::getOut(guards[1]);
    Street::getOut(Player::current());
    test::frames(5);

    CHECK(test::choose("Get in my car at once"));
    Street::sit(Player::current(), car, seats::driver);
    test::frames(5);
    CHECK(Street::isIn(guards[0], car, gunSeat));
    CHECK(Street::isIn(guards[1], car, seats::passenger));
    CHECK(test::choose("Get in my car at once"));
    for (const Person &guard : guards) {
        Street::getOut(guard);
    }
    Street::getOut(Player::current());
    leave();
}

/* --- Clothes and guns ------------------------------------------------------------------------ */

namespace {

using Load = test::Recorded<natives::outfitLoaded>;
using Wear = test::Recorded<natives::pedWear>;

constexpr uint32_t sight = 10;
constexpr auto rail = WeaponSlot{0x9ebf46a4};

void currentWeapon(NativeContext *context) {
    *static_cast<Weapon *>(context->args[2].p) = Weapon::KloseK17;
}

/* Everybody has two everyday outfits. */
detail::GameOutfit findOutfit(uint64_t model, uint32_t variant) {
    Street::addModel(model);
    const bool isThere = variant == outfitNames[1].variant || variant == outfitNames[2].variant;
    return {.id = isThere ? variant : 1, .variant = variant};
}

/* The page about two guards. */
void openLooks() {
    meet(PersonGroup::None);
    test::put(addresses::inventoryOf, +[](uint32_t) -> uintptr_t { return 0; });
    test::putRest(needs<outfitNeeds, Inventory::weaponNeeds, Gun::partNeeds>);
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    test::put(addresses::outfitFind, findOutfit);
    Load::use();
    Load::result = 1;
    Wear::use();
    CHECK(test::choose("Clothes and guns"));
}

void closeLooks() {
    test::press(buttons::circle);
    leave();
}

} // namespace

TEST(oneGuardGetsOtherClothes) {
    openLooks();
    CHECK(test::choose("Other clothes"));
    test::frames(20);
    CHECK_EQUAL(Wear::count, 2);

    CHECK(test::select("Guard (0 = all)"));
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    Wear::use();
    CHECK(test::choose("Outfit"));
    test::frames(20);
    CHECK_EQUAL(Wear::count, 1);
    CHECK_EQUAL(Wear::args[0].u, Street::person(2).handle().lo);
    CHECK_EQUAL(static_cast<uint32_t>(Wear::args[3].u), outfitNames[1].variant);

    CHECK(test::select("Guard (0 = all)"));
    test::press(buttons::padRight);
    CHECK(test::choose("Other clothes"));
    CHECK_EQUAL(test::game.help, "There is no bodyguard with this number.");
    CHECK(test::select("Guard (0 = all)"));
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::padLeft);
    }
    closeLooks();
}

TEST(newGuardsGetRandomClothesOfTheirModel) {
    openLooks();
    test::press(buttons::circle);
    Wear::use();
    CHECK(test::choose("Random look per guard"));
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    CHECK_EQUAL(Wear::count, 0); /* not before they are out */
    const int32_t slot = Street::next - 1;
    Street::bringOut(slot);
    test::frames(20);
    CHECK_EQUAL(Wear::count, 1);
    CHECK_EQUAL(Wear::args[0].u, Street::person(slot).handle().lo);
    const auto variant = static_cast<uint32_t>(Wear::args[3].u);
    CHECK(variant == outfitNames[1].variant || variant == outfitNames[2].variant);

    CHECK(test::choose("Random look per guard"));
    CHECK(test::choose("Spawn bodyguard(s)"));
    test::frames(10);
    Street::bringOut(Street::next - 1);
    test::frames(20);
    CHECK_EQUAL(Wear::count, 1);
    leave();
}

TEST(onlyGuardsWithTheSameKindOfBodyLookLikeMe) {
    constexpr uint64_t jason = hashOf("player_story000_01");
    constexpr size_t archetypeField = 0x20;
    constexpr size_t modelField = 0x60;
    alignas(8) static uint8_t own[0x80];
    alignas(8) static uint8_t lists[0x80];
    const void *const type = own;
    const uint64_t outfit = 7;
    openLooks();
    std::memcpy(own + modelField, &jason, sizeof jason);
    std::memcpy(fake::playerObject + archetypeField, &type, sizeof type);
    std::memcpy(lists, &outfit, sizeof outfit);
    test::put(menu::natives::partListOpen, +[](NativeContext *context) { context->result[0].u = 0; });
    test::put(menu::addresses::partLists, static_cast<uint8_t *>(lists));
    test::put(menu::addresses::partListLoad, +[](uint32_t, int32_t, menu::abi::PartListLoadOptions) { return true; });
    test::putRest(needs<Lookalike::needs>);

    Street::setModel(hashOf("player_story000_00"));
    CHECK(test::choose("Look like me"));
    CHECK_EQUAL(test::game.help, "Your look only fits guards with a body like yours.");
    test::frames(20);
    CHECK_EQUAL(Wear::count, 0);

    Street::setModel(jason);
    CHECK(test::choose("Look like me"));
    test::frames(20);
    CHECK_EQUAL(Wear::count, 2);
    Street::setModel(0);
    const void *const nothing = nullptr;
    std::memcpy(fake::playerObject + archetypeField, &nothing, sizeof nothing);
    closeLooks();
}

TEST(theGunsOfAllGuardsChangeTogether) {
    openLooks();
    test::FakeGun gun(Weapon::KloseK17);
    gun.sell(sight, rail, test::FakeGun::attachment, {test::FakeGun::optional, test::FakeGun::optic});
    test::put(natives::pedCurrentWeapon, currentWeapon);
    CHECK(test::choose("Weapon Editor"));
    CHECK(test::shows("Klose K17"));
    CHECK(test::choose("Fully equip"));
    test::frames(12);
    CHECK(gun.worn() == std::vector<uint32_t>({sight}));
    CHECK_EQUAL(gun.commits, 2); /* once for each guard */
    test::press(buttons::circle);

    CHECK(test::select("Guard (0 = all)"));
    test::press(buttons::padRight);
    CHECK(test::choose("Weapon Editor"));
    CHECK(test::choose("Attachments"));
    CHECK(test::select("Optic"));
    test::press(buttons::padLeft);
    test::frames(12);
    CHECK(gun.worn().empty());
    CHECK_EQUAL(gun.commits, 3);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::select("Guard (0 = all)"));
    test::press(buttons::padLeft);
    closeLooks();
}
