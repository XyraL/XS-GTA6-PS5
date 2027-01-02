#include "bodyguard/bodyguard.hpp"

#include "animations/animations.hpp"
#include "bodyguard/foes.hpp"
#include "bodyguard/followers.hpp"
#include "bodyguard/formation.hpp"
#include "bodyguard/leavers.hpp"
#include "bodyguard/loyalty.hpp"
#include "bodyguard/ride_fight.hpp"
#include "common/arming.hpp"
#include "common/fight.hpp"
#include "common/open_place.hpp"
#include "common/people.hpp"
#include "common/spawned.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace {

constexpr int32_t mostGuards = FormationOrders::most;

constexpr Weapon weapons[] = {
    Weapon::None,    Weapon::GirardiES9, Weapon::AdBPD90, Weapon::FortuneAndSonMoreland850,
    Weapon::Duke556, Weapon::KozlovKZ59, Weapon::AdBM350,
};
constexpr const char *weaponNames[] = {
    "None", "Girardi ES9", "AdB PD-90", "Fortune & Son Moreland 850", "Duke 556", "Kozlov KZ-59", "AdB M350", nullptr,
};
static_assert(count(weaponNames) == count(weapons) + 1, "one name for each weapon");

int32_t amount;
int32_t weapon;
int32_t targets;
bool invincible;
bool following;
bool boardsAtOnce;
bool attackTarget;
bool holdFire;
int32_t chaseDistance;
int32_t stayingCount;
bool gunSeatsFirst;
int32_t formation;
int32_t spacing;
uint64_t model;
bool randomModels;
bool randomLook;
int32_t chosen; /* the guard to delete, from 1 */

Spawned<Person, mostGuards> guards;
int32_t wanted; /* still to come */
FormationOrders orders;
Followers followers;
Vehicle boarded; /* the player's, for which the guards were already asked */
Arming arming;
float fightLeft; /* seconds, after the player shot */
bool inFight;
Foes foes;
uint32_t lookedAt; /* the frame in which they looked for foes */
RideFight rideFight;
FixedList<Person, mostGuards> staying; /* beside the player, also in a fight */
int32_t seatChanges;                   /* to the guns of the vehicle that the player is in */

Loyalty loyalty;
Leavers leavers;

enum class Attack : uint8_t {
    None,
    Going,
    GivenUp, /* they could not get at the target */
    Back,    /* they went too far, and come back first */
};

struct AttackOrder {
    Person guard;
    Person target;
    Attack state = Attack::None;
    int32_t tries = 0;    /* in a row, for the same target */
    uint32_t givenAt = 0; /* the frame */
};

/* Whom each guard was told to attack. */
class AttackOrders {
  public:
    void put(const AttackOrder &order) {
        forget(order.guard);
        orders_.add(order);
        orders_[orders_.size() - 1].givenAt = tickNumber();
    }

    /* None when they were not told to attack anybody. */
    [[nodiscard]] AttackOrder of(const Person &guard) const {
        for (const AttackOrder &order : orders_) {
            if (order.guard == guard) {
                return order;
            }
        }
        return {};
    }

    [[nodiscard]] bool isGoing(const Person &guard) const { return of(guard).state == Attack::Going; }

    void forget(const Person &guard) {
        for (int32_t i = orders_.size() - 1; i >= 0; i--) {
            if (orders_[i].guard == guard) {
                orders_.remove(i);
            }
        }
    }

    void forgetGone() {
        for (int32_t i = orders_.size() - 1; i >= 0; i--) {
            if (!orders_[i].guard) {
                orders_.remove(i);
            }
        }
    }

    void forgetAll() { orders_.clear(); }

  private:
    FixedList<AttackOrder, mostGuards> orders_;
};

AttackOrders attacks;

/* --- New guards ------------------------------------------------------------------------------ */

void appeared(const Person &guard) {
    if (guard) {
        addGuard(guard);
        if (randomLook && guards.has(guard)) {
            dressAtRandom(guard);
        }
    } else {
        wanted = 0;
        showHelp("The bodyguard did not load. Try again.");
    }
}

uint64_t nextModel() {
    if (randomModels) {
        return randomModel(peopleGroups[randomBelow(2) == 0 ? peopleGroup::emergency : peopleGroup::gangs]);
    }
    return model != 0 ? model : randomModel(peopleGroups[0]);
}

void spawnNext() {
    constexpr float nearest = 2.0F; /* metres */
    constexpr float farthest = 5.0F;
    const Player player = Player::current();
    const PersonRequest request = {
        .model = nextModel(),
        .position = openPlaceAround(player, nearest, farthest),
        .forward = player.forward(),
    };
    if (requestPerson(request, appeared)) {
        wanted--;
    }
}

/* --- What they do ---------------------------------------------------------------------------- */

bool mayShoot() {
    return !holdFire || fightLeft > 0.0F;
}

Person aimedPerson() {
    constexpr float reach = 150.0F;
    RayEnd aim;
    if (!attackTarget || !padInput().isHeld(buttons::l2) || !cameraRay(reach, aim)) {
        return {};
    }
    const Person person = aim.entity.asPerson();
    const bool isOurs = guards.has(person) || person == Player::current() || groupOf(person) == PersonGroup::Player;
    return isOurs ? Person() : person;
}

/* Those who should be attacked now. */
const Foes &currentFoes() {
    constexpr uint32_t framesBetween = 15;
    if (!mayShoot()) {
        foes.forgetAll();
    } else if (tickNumber() - lookedAt >= framesBetween) {
        lookedAt = tickNumber();
        guards.forgetGone();
        foes.update(static_cast<Targets>(targets), guards);
    }
    return foes;
}

/* Or they would go on with the attack, and stand there when nobody is left to shoot at. */
void stopFighting(const Person &guard) {
    if (!guard.vehicle()) {
        guard.stop();
    }
}

void callBack(const Person &guard, const Person &target, Attack state) {
    attacks.put({.guard = guard, .target = target, .state = state});
    stopFighting(guard);
    orders.forget();
    if (following) {
        guard.followPlayer();
    }
}

int32_t countOthers(const Person &foe, const Person &guard) {
    int32_t others = 0;
    for (const Person &other : guards) {
        const AttackOrder order = attacks.of(other);
        others += other != guard && order.state == Attack::Going && order.target == foe ? 1 : 0;
    }
    return others;
}

/* They shoot as long as somebody is near, and do not give up: there is nothing else to do in a vehicle. */
void fightFromVehicle(const Person &guard, const Person &aimed) {
    constexpr float reach = 90.0F; /* metres */
    const AttackOrder last = attacks.of(guard);
    const bool isGoing = last.state == Attack::Going;
    const Person target =
        aimed ? aimed : currentFoes().choose(guard, isGoing ? last.target : Person(), {}, countOthers);
    if (!target || guard.distanceTo(target) > reach) {
        return;
    }
    if (!isGoing) {
        natives::pedLeaveCrew.call(guard);
    }
    if (!isGoing || target != last.target) {
        attacks.put({.guard = guard, .target = target, .state = Attack::Going, .tries = 1});
    }
    rideFight.attack(guard, target);
}

/* The player got out, but somebody who shoots stays in their seat. */
bool isGettingOut(const Person &guard) {
    constexpr uint32_t patience = 90; /* frames */
    if (!rideFight.forget(guard) && !guard.vehicle()) {
        return false;
    }
    attacks.forget(guard);
    if (guard.vehicle() && menu::natives::pedLeaveVehicle.isKnown() && isTick(patience)) {
        menu::natives::pedLeaveVehicle.call(guard, 0, 0);
    }
    return static_cast<bool>(guard.vehicle());
}

/* An order starts an attack from the beginning, so somebody who already fights does not get it again. Those who stopped
 * do: they lost sight of their target, for example. When that does not help, or the player walks on, they leave the
 * target alone for a while. Nobody in the player's crew obeys an attack: they stay with the player. */
void letFight(const Person &guard, const Person &aimed) {
    constexpr uint32_t patience = 90; /* frames */
    constexpr uint32_t rest = 450;
    constexpr uint32_t shortest = 60;
    constexpr int32_t mostTries = 2;
    constexpr float near = 15.0F; /* metres */
    const AttackOrder last = attacks.of(guard);
    const uint32_t age = tickNumber() - last.givenAt;
    const bool isGoing = last.state == Attack::Going;
    const bool isResting = last.state == Attack::GivenUp && age < rest;
    const bool isIdle =
        isGoing && age > patience && !isFighting(guard, last.target) && !currentFoes().areFoughtBy(guard);
    Person target = aimed;
    if (!target) {
        const bool goesOn = isGoing && !isIdle && currentFoes().has(last.target);
        const bool isNew = goesOn && age < shortest;
        target = isNew ? last.target
                       : currentFoes().choose(guard, goesOn ? last.target : Person(),
                                              isResting ? last.target : Person(), countOthers);
    }
    const bool isSame = isGoing && target == last.target;
    if (!target || (isSame && !isIdle)) {
        return;
    }
    if (isSame && (last.tries >= mostTries || guard.distanceTo(Player::current()) > near)) {
        callBack(guard, target, Attack::GivenUp);
        return;
    }
    natives::pedLeaveCrew.call(guard);
    guard.attack(target);
    attacks.put({.guard = guard, .target = target, .state = Attack::Going, .tries = isSame ? last.tries + 1 : 1});
}

void endFight() {
    for (const Person &guard : guards) {
        if (isInConvoy(guard)) {
            continue;
        }
        if (attacks.isGoing(guard)) {
            stopFighting(guard);
        }
        if (following) {
            guard.followPlayer();
        }
    }
    attacks.forgetAll();
    rideFight.forgetAll();
}

/* --- Whose side they are on ------------------------------------------------------------------- */

/* They are no longer one of the guards. */
void dismiss(const Person &guard) {
    attacks.forget(guard);
    rideFight.forget(guard);
    followers.forget(guard);
    guards.forget(guard);
}

bool deleteGuard(const Person &guard) {
    dismiss(guard);
    return leavers.remove(guard);
}

/* Who turns around again and again has to go. */
void takeBack(const Person &guard, const Person &opponent) {
    const bool isDriving = isInConvoy(guard);
    if (!loyalty.settle(guard, opponent, isDriving)) {
        deleteGuard(guard);
        showHelp("A bodyguard turned against you and was sent away.");
    } else if (!isDriving) {
        callGuard(guard);
    }
}

/* A shot of the player or a crime makes the game turn some of them around. */
void keepAllLoyal() {
    for (int32_t i = guards.size() - 1; i >= 0; i--) {
        const Person guard = guards[i];
        if (!guard.isAlive()) {
            continue;
        }
        keepLoyal(guard);
        const Person opponent = loyalty.opponentOf(guard, guards);
        if (opponent && !loyalty.isSettling(guard)) {
            takeBack(guard, opponent);
        }
    }
}

/* So that nobody gets far who turns on the player because of a shot. */
void watchGuards() {
    constexpr uint32_t framesBetween = 5;
    loyalty.watch(guards);
    if (fightLeft <= 0.0F || !isTick(framesBetween)) {
        return;
    }
    for (int32_t i = guards.size() - 1; i >= 0; i--) {
        const Person guard = guards[i];
        if (guard.isAlive() && !loyalty.isSettling(guard) && loyalty.isAfterPlayer(guard)) {
            takeBack(guard, Player::current());
        }
    }
}

/* The first ones of those who follow on foot or with the player. */
void chooseStaying() {
    static FixedList<Person, mostGuards> chosenOnes;
    chosenOnes.clear();
    for (const Person &guard : guards) {
        if (following && chosenOnes.size() < stayingCount && guard.isAlive() && !isInConvoy(guard)) {
            chosenOnes.add(guard);
        }
    }
    for (const Person &guard : guards) {
        if (chosenOnes.has(guard) != staying.has(guard)) {
            trainFriend(guard, chosenOnes.has(guard));
        }
    }
    staying = chosenOnes;
}

void fight(const Person &guard, const Person &aimed) {
    if (!inFight) {
        return;
    }
    const Vehicle vehicle = guard.vehicle();
    const bool isRiding = vehicle && (vehicle == Player::current().vehicle() || isInConvoy(guard));
    if (isRiding) {
        const bool isDriver =
            menu::natives::pedSeat.isKnown() && menu::natives::pedSeat.call<int32_t>(guard) == seats::driver;
        if (!isDriver) {
            fightFromVehicle(guard, aimed);
        }
    } else if (!isGettingOut(guard)) {
        letFight(guard, aimed);
    }
}

void think() {
    constexpr float beside = 12.0F; /* metres */
    keepAllLoyal();
    chooseStaying();
    const Person aimed = mayShoot() ? aimedPerson() : Person();
    const bool isAnybodyToFight = aimed || !currentFoes().isEmpty();
    attacks.forgetGone();
    if (inFight != isAnybodyToFight) {
        inFight = !inFight;
        orders.forget();
        if (!inFight) {
            endFight();
        }
    }
    for (const Person &guard : guards) {
        constexpr float ofTheWay = 0.5F; /* or they would turn around as soon as they are back within reach */
        if (isDrivingInConvoy(guard)) {
            continue;
        }
        const Attack state = attacks.of(guard).state;
        const float chase = static_cast<float>(chaseDistance);
        const float farthest = staying.has(guard) && chase > beside ? beside : chase;
        const float reach = farthest * (state == Attack::Back ? ofTheWay : 1.0F);
        if (isInConvoy(guard) || guard.distanceTo(Player::current()) <= reach) {
            fight(guard, aimed);
        } else if (state == Attack::Going) {
            callBack(guard, {}, Attack::Back);
        }
    }
}

bool isAnyInConvoy() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Person &guard : guards) {
        if (isInConvoy(guard)) {
            return true;
        }
    }
    return false;
}

/* Those who fight have something else to do. */
void walkAlong() {
    const auto chosenFormation = static_cast<Formation>(formation);
    const bool isInFormation = !inFight && chosenFormation != Formation::Loose;
    if (Player::current().vehicle() || isAnyInConvoy()) {
        orders.forget();
    } else if (!inFight) {
        orders.update(guards, chosenFormation, static_cast<float>(spacing));
    }
    for (const Person &guard : guards) {
        if (isInFormation || isInConvoy(guard) || attacks.isGoing(guard) || !guard.isAlive()) {
            followers.forget(guard);
        } else {
            followers.lead(guard);
        }
    }
}

void sitDown(const Person &guard, const Vehicle &vehicle, int32_t seat) {
    guard.enter(vehicle, seat);
    attacks.forget(guard); /* they stopped for it */
    rideFight.forget(guard);
    followers.forget(guard);
}

/* Those with a gun of the vehicle come first. They may be outside, like the one at the back of a pickup truck. */
FixedList<int32_t, mostGuards> freeSeats(const Vehicle &vehicle) {
    FixedList<int32_t, mostGuards> seats;
    const int32_t insideEnd = vehicle.insideSeatCount() + seats::driver;
    const int32_t end = gunSeatsFirst ? vehicle.seatCount() + seats::driver : insideEnd;
    for (int32_t seat = seats::passenger; gunSeatsFirst && seat < end; seat++) {
        if (vehicle.isSeatFree(seat) && isGunSeat(vehicle, seat)) {
            seats.add(seat);
        }
    }
    for (int32_t seat = seats::passenger; seat < insideEnd; seat++) {
        if (vehicle.isSeatFree(seat) && !seats.has(seat)) {
            seats.add(seat);
        }
    }
    return seats;
}

/* Gives them the free seats at once. */
void fillSeats(const Vehicle &vehicle) {
    const FixedList<int32_t, mostGuards> seats = freeSeats(vehicle);
    int32_t next = 0;
    for (const Person &guard : guards) {
        if (guard.isAlive() && guard.vehicle() != vehicle && next < seats.size()) {
            sitDown(guard, vehicle, seats[next++]);
        }
    }
}

/* The game gives them any seat. So one of them moves over to each gun that is free. */
void manGuns() {
    constexpr int32_t mostChanges = 6; /* in case the game puts them back */
    const Vehicle vehicle = Player::current().vehicle();
    if (!vehicle || !gunSeatsFirst || !following || isConvoyOn() || !menu::natives::pedSeat.isKnown()) {
        return;
    }
    const int32_t end = vehicle.seatCount() + seats::driver;
    for (int32_t seat = seats::passenger; seat < end && seatChanges < mostChanges; seat++) {
        if (!vehicle.isSeatFree(seat) || !isGunSeat(vehicle, seat)) {
            continue;
        }
        for (const Person &guard : guards) {
            if (!guard.isAlive() || guard.vehicle() != vehicle) {
                continue;
            }
            const auto current = menu::natives::pedSeat.call<int32_t>(guard);
            if (current >= seats::passenger && !isGunSeat(vehicle, current)) {
                sitDown(guard, vehicle, seat);
                seatChanges++;
                break;
            }
        }
    }
}

/* Once for each time that the player gets in, so that they may get out again. */
void boardAtOnce() {
    const Vehicle vehicle = Player::current().vehicle();
    if (vehicle == boarded) {
        return;
    }
    boarded = vehicle;
    seatChanges = 0;
    if (vehicle && boardsAtOnce && following && !isConvoyOn()) {
        fillSeats(vehicle);
    }
}

void frame() {
    constexpr uint32_t placeFrames = 15;
    constexpr uint32_t thinkFrames = 30;
    constexpr float fightSeconds = 10.0F;
    if (wanted > 0) {
        spawnNext();
    }
    const bool isShooting = isPlayerShooting();
    const bool isFirstShot = isShooting && fightLeft <= 0.0F;
    if (isShooting) {
        fightLeft = fightSeconds;
    } else if (fightLeft > 0.0F) {
        fightLeft -= frameSeconds();
    }
    leavers.update();
    guards.forgetGone();
    if (guards.isEmpty()) {
        return;
    }
    if (isFirstShot) {
        for (const Person &guard : guards) {
            if (guard.isAlive()) {
                keepLoyal(guard);
            }
        }
    }
    watchGuards();
    boardAtOnce();
    rideFight.watch();
    if (following && isTick(placeFrames)) {
        walkAlong();
    }
    if (isTick(thinkFrames)) {
        manGuns();
        think();
    }
    if (arming.isDone()) {
        eachGuard([](const Person &guard) { guard.inventory().equip(guardWeapon()); });
        attacks.forgetAll(); /* without a gun they gave up */
    }
}

/* --- The page -------------------------------------------------------------------------------- */

void changeInvincible() {
    eachGuard([](const Person &guard) { guard.setInvincible(invincible); });
}

void changeFollowing() {
    orders.forget();
    followers.forgetAll();
    attacks.forgetAll();
    rideFight.forgetAll();
    if (following) {
        eachGuard([](const Person &guard) { guard.followPlayer(); });
    } else {
        eachGuard([](const Person &guard) { guard.stopFollowing(); });
    }
}

void giveWeapon() {
    guards.forgetGone();
    if (guards.isEmpty() || guardWeapon() == Weapon::None) {
        showHelp("Choose a weapon and spawn a bodyguard first.");
    }
    eachGuard([](const Person &guard) { arming.give(guard, guardWeapon()); });
}

void reviveNear() {
    constexpr float radius = 5.0F;
    static bool any;
    any = false;
    eachNear(EntityKind::Person, radius, [](const Entity &entity) {
        const Person person = entity.asPerson();
        if (!person.isAlive()) {
            person.revive();
            any = true;
        }
    });
    if (!any) {
        showHelp("There is nobody dead next to you.");
    }
}

void deleteOne() {
    guards.forgetGone();
    if (chosen > guards.size()) {
        showHelp("There is no bodyguard with that number.");
        return;
    }
    deleteGuard(Person(guards[chosen - 1]));
}

void deleteAll() {
    wanted = 0;
    guards.forgetGone();
    if (guards.isEmpty()) {
        showHelp("There are no bodyguards.");
    }
    while (!guards.isEmpty()) {
        deleteGuard(Person(guards[guards.size() - 1]));
    }
}

/* --- Others who follow the player ------------------------------------------------------------- */

/* The number of the crew that somebody belongs to, or -1. */
int32_t crewOf(const Person &person) {
    constexpr int32_t none = -1;
    auto *const find = menu::addresses::crewMember.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = person.object();
    const uintptr_t member = find && object ? find(memory::read<uint32_t>(object + values::entityId.get())) : 0;
    if (!member || memory::read<int32_t>(member + menu::values::crewMemberCrews.get()) <= 0) {
        return none;
    }
    return memory::read<uint8_t>(member + menu::values::crewMemberCrew.get());
}

/* The guards who are with the player, and everybody else in their crew, but not who belongs to a mission. */
FixedList<Person, 32> companions() {
    constexpr float radius = 200.0F;
    static FixedList<Person, 32> found;
    static int32_t crew;
    found.clear();
    crew = crewOf(Player::current());
    eachNear(EntityKind::Person, radius, [](const Entity &entity) {
        const Person person = entity.asPerson();
        const bool isMember = crew >= 0 && crewOf(person) == crew;
        const bool isCalled = attacks.isGoing(person) || (following && !isInConvoy(person));
        if (guards.has(person) ? isMember || isCalled : isMember && !person.isFromMission()) {
            found.add(person);
        }
    });
    return found;
}

void sendAway() {
    const FixedList<Person, 32> people = companions();
    for (const Person &person : people) {
        person.stopFollowing();
        if (guards.has(person)) {
            dismiss(person);
            leavers.letGo(person);
        } else {
            walkAround(person);
        }
    }
    orders.forget();
    if (people.isEmpty()) {
        showHelp("Nobody follows you.");
    }
}

void deleteCompanions() {
    const FixedList<Person, 32> people = companions();
    for (const Person &person : people) {
        if (guards.has(person)) {
            deleteGuard(person);
        } else {
            person.remove();
        }
    }
    if (people.isEmpty()) {
        showHelp("Nobody follows you.");
    }
}

void takeAlong() {
    const Vehicle vehicle = Player::current().vehicle();
    guards.forgetGone();
    if (!vehicle || guards.isEmpty()) {
        showHelp("Get in a vehicle and spawn a bodyguard first.");
        return;
    }
    fillSeats(vehicle);
}

void killAll() {
    guards.forgetGone();
    while (!guards.isEmpty()) {
        const Person guard = guards[guards.size() - 1];
        dismiss(guard);
        guard.kill();
        if (guard.isAlive()) {
            leavers.letGo(guard);
        }
    }
}

void reset() {
    guards.forgetAll();
    wanted = 0;
    chosen = 1;
    fightLeft = 0.0F;
    inFight = false;
    attacks.forgetAll();
    foes.forgetAll();
    lookedAt = 0;
    rideFight.forgetAll();
    staying.clear();
    loyalty.forgetAll();
    leavers.forgetAll();
    seatChanges = 0;
    arming.forget();
    orders.forget();
    followers.forgetAll();
    boarded = {};
}

constexpr IntRange amountRange = {.min = 1, .max = mostGuards, .step = 1, .initial = 1};
constexpr IntRange chaseRange = {.min = 10, .max = 150, .step = 10, .initial = 60};
constexpr IntRange stayingRange = {.min = 0, .max = mostGuards, .step = 1, .initial = 1};
constexpr IntRange spacingRange = {.min = 1, .max = 8, .step = 1, .initial = 2};
constexpr IntRange chosenRange = {.min = 1, .max = mostGuards, .step = 1, .initial = 1};

const Setting settings[] = {
    {"guard_count", amount, amountRange},     {"guard_chase", chaseDistance, chaseRange},
    {"guard_weapon", weapon, weaponNames, 1}, {"guard_invincible", invincible, true},
    {"guard_attack", attackTarget, true},     {"guard_follow", following, true},
    {"guard_hold_fire", holdFire, false},     {"guard_formation", formation, formationNames, 0},
    {"guard_spacing", spacing, spacingRange}, {"guard_targets", targets, targetNames, 0},
    {"guard_in_car", boardsAtOnce, false},    {"guard_staying", stayingCount, stayingRange},
    {"guard_gun_seats", gunSeatsFirst, true},
};

void chooseModel(const CatalogEntry &entry) {
    model = entry.id;
    randomModels = false;
    showHelp(entry.name);
}

extern Page modelPage;

void openModels(const Page & /*page*/) {
    static Catalog models;
    models = {.groups = peopleGroups, .choose = chooseModel, .gameNameOf = guideNameOf};
    models.open(modelPage);
}

Page modelPage = {.title = "Pick model", .opened = openModels, .keepsRows = true};

constexpr const OffsetId *removeNeeds = needs<Entity::removeNeeds>;
constexpr auto companionNeeds = listOf<nearbyNeeds, menu::addresses::crewMember>;

constexpr Item manageItems[] = {
    Section("Your guards"),
    Action("Delete all bodyguards", deleteAll).needs(removeNeeds),
    Number("Guard to delete", chosen, chosenRange).about("1 is the first one you spawned"),
    Action("Delete this guard", deleteOne).needs(removeNeeds),
    Action("Kill all bodyguards", killAll).needs(needs<Person::healthNeeds>),
    Section("Everybody who follows me"),
    Action("Send away", sendAway)
        .needs(needs<companionNeeds, Person::followNeeds, menu::natives::pedWander>)
        .about("Your guards hand in their guns and walk off; not those of a mission"),
    Action("Delete", deleteCompanions)
        .needs(needs<companionNeeds, Entity::removeNeeds>)
        .about("Everybody who follows you; not those of a mission"),
};

constexpr Page manageGuardsPage = {.title = "Manage guards", .items = manageItems};

constexpr Item items[] = {
    Action("Spawn bodyguard(s)", [] { wanted = amount; })
        .needs(needs<personNeeds, fightNeeds, Person::followNeeds, natives::pedAccuracy>)
        .about("As many as Count says; up to 16 at the same time"),
    Number("Count", amount, amountRange),
    Section("Model"),
    Submenu("Pick model", modelPage).about("Switches Random model per guard off"),
    Toggle("Random look per guard", randomLook)
        .needs(needs<outfitNeeds>)
        .about("New guards get random clothes of their model; most models have a few"),
    Toggle("Random model per guard", randomModels).about("New guards are emergency workers and gang members"),
    Section("Behaviour"),
    Toggle("Invincible", invincible).onChange(changeInvincible).needs(needs<Entity::invincibleNeeds>),
    Toggle("Follow me", following).onChange(changeFollowing).needs(needs<Followers::needs>),
    Toggle("Get in my car at once", boardsAtOnce)
        .onChange([] { boarded = {}; })
        .needs(needs<Person::enterNeeds, Vehicle::seatNeeds>)
        .about("They sit in the free seats as soon as you get in. Not while Convoy is on"),
    Toggle("Take gun seats first", gunSeatsFirst)
        .needs(needs<Person::enterNeeds, Vehicle::seatNeeds, menu::natives::vehicleGunSeat, menu::natives::pedSeat>)
        .about("In a vehicle with mounted guns, they man those before the other seats"),
    Number("Guards who stay beside me", stayingCount, stayingRange)
        .about("They fight too, but never go more than 12 m away from you"),
    Choice("They attack", targets, targetNames)
        .needs(needs<fightNeeds, friendNeeds, attackerNeeds, nearbyNeeds>)
        .about("My enemies: whoever attacks you or a guard. The others also pick fights, within 40 m"),
    Toggle("Attack my target", attackTarget)
        .needs(needs<fightNeeds, cameraRayNeeds>)
        .about("Aim at somebody with L2 and they attack too"),
    Toggle("Hold fire until I shoot", holdFire)
        .needs(needs<menu::natives::pedShooting>)
        .about("They stop again 10 seconds after your last shot"),
    Number("Max chase distance (m)", chaseDistance, chaseRange)
        .about("They come back when they are further away from you than this"),
    Choice("Formation", formation, formationNames).needs(needs<formationNeeds>),
    Number("Spacing (m)", spacing, spacingRange).about("For Formation: the distance between them"),
    Section("Equipment"),
    Choice("Weapon", weapon, weaponNames).about("For new guards; the row below gives it to those you have"),
    Action("Give weapon to guards", giveWeapon).needs(needs<Inventory::weaponNeeds>),
    Submenu("Clothes and guns", guardLooksPage),
    Submenu("Animations", animationsPage),
    Section("Other actions"),
    Action("Put guards in my car", takeAlong)
        .needs(needs<Person::enterNeeds, Vehicle::seatNeeds>)
        .about("They take the free seats at once"),
    Action("Revive dead ped next to me", reviveNear)
        .needs(needs<Person::reviveNeeds, nearbyNeeds>)
        .about("Everybody dead within 5 m"),
    Submenu("Manage guards", manageGuardsPage).icon(icons::cross).about("Send them away or delete them, one or all"),
};

} // namespace

Weapon guardWeapon() {
    return weapons[weapon];
}

void eachGuard(void (*visit)(const Person &guard)) {
    guards.forgetGone();
    for (const Person &guard : guards) {
        visit(guard);
    }
}

void addGuard(const Person &person) {
    constexpr int32_t accuracy = 60;
    if (groupOf(person) == PersonGroup::Police) {
        wanted = 0;
        person.remove();
        showHelp("Police turn against you as soon as you are wanted. Pick somebody else, security for example.");
        return;
    }
    guards.forgetGone();
    if (guards.size() >= mostGuards) {
        deleteGuard(Person(guards[0]));
    }
    guards.add(person);
    keepLoyal(person);
    if (following) {
        person.followPlayer();
    }
    makeBrave(person);
    trainFriend(person, false);
    person.setAccuracy(accuracy);
    person.setInvincible(invincible);
    arming.give(person, guardWeapon());
}

void callGuard(const Person &guard) {
    orders.forget();
    followers.forget(guard);
    attacks.forget(guard);
    rideFight.forget(guard);
    if (following) {
        guard.followPlayer();
    }
}

Person findTarget() {
    if (!mayShoot()) {
        return {};
    }
    const Person aimed = aimedPerson();
    return aimed ? aimed : currentFoes().nearest();
}

bool areGuardsFighting() {
    return inFight;
}

const Feature bodyguardFeature = {.settings = settings, .init = reset, .frame = frame};

const Page bodyguardPage = {.title = "Bodyguard Menu", .items = items};
