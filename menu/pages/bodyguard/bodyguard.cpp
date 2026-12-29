#include "bodyguard/bodyguard.hpp"

#include "animations/animations.hpp"
#include "bodyguard/foes.hpp"
#include "bodyguard/formation.hpp"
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
bool attackTarget;
bool holdFire;
int32_t chaseDistance;
int32_t formation;
int32_t spacing;
uint64_t model;
bool randomModels;
bool randomLook;
int32_t chosen; /* the guard to delete, from 1 */

Spawned<Person, mostGuards> guards;
int32_t wanted; /* still to come */
FormationOrders orders;
Arming arming;
float fightLeft; /* seconds, after the player shot */
bool inFight;
Foes foes;
uint32_t lookedAt; /* the frame in which they looked for foes */

struct AttackOrder {
    Person guard;
    Person target;
    uint32_t givenAt = 0; /* the frame */
};

/* Whom each guard was told to attack. */
class AttackOrders {
  public:
    void add(const Person &guard, const Person &target) {
        forget(guard);
        orders_.add({.guard = guard, .target = target, .givenAt = frameNumber()});
    }

    /* nullptr when they were not told to attack anybody. */
    [[nodiscard]] const AttackOrder *of(const Person &guard) const {
        for (const AttackOrder &order : orders_) {
            if (order.guard == guard) {
                return &order;
            }
        }
        return nullptr;
    }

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
        if (randomLook) {
            dressAtRandom(guard);
        }
    } else {
        wanted = 0;
        showHelp("The bodyguard did not load. Try again.");
    }
}

uint64_t nextModel() {
    constexpr int32_t armedGroups = 3; /* the police, emergency services and gangs */
    if (randomModels) {
        return randomModel(peopleGroups[peopleGroup::police + randomBelow(armedGroups)]);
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
    return guards.has(person) ? Person() : person;
}

/* Those who should be attacked now. */
const Foes &currentFoes() {
    constexpr uint32_t framesBetween = 15;
    if (!mayShoot()) {
        foes.forgetAll();
    } else if (frameNumber() - lookedAt >= framesBetween) {
        lookedAt = frameNumber();
        guards.forgetGone();
        foes.update(static_cast<Targets>(targets), guards);
    }
    return foes;
}

/* An order starts an attack from the beginning, so somebody who already fights does not get it again. Those who stopped
 * do, or else they would stand there: they lost sight of their target, for example. Nobody in the player's crew obeys
 * it: they stay with the player. */
void letFight(const Person &guard, const Person &aimed) {
    constexpr uint32_t patience = 90; /* frames */
    const AttackOrder *const last = attacks.of(guard);
    const Person before = last ? last->target : Person();
    const bool isIdle = last && frameNumber() - last->givenAt > patience && !isFighting(guard, before) &&
                        !currentFoes().areFoughtBy(guard);
    Person target = aimed;
    if (!target) {
        target = !isIdle && currentFoes().has(before) ? before : currentFoes().nearestTo(guard);
    }
    if (target && (target != before || isIdle)) {
        natives::pedLeaveCrew.call(guard);
        guard.attack(target);
        attacks.add(guard, target);
    }
}

void callBack(const Person &guard) {
    attacks.forget(guard);
    guard.stop();
    orders.forget();
    if (following) {
        guard.followPlayer();
    }
}

void endFight() {
    attacks.forgetAll();
    for (const Person &guard : guards) {
        if (following && !isInConvoy(guard)) {
            guard.followPlayer();
        }
    }
}

void think() {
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
        const bool isTooFar = guard.distanceTo(Player::current()) > static_cast<float>(chaseDistance);
        if (isDrivingInConvoy(guard)) {
            continue;
        }
        if (isInConvoy(guard) || !isTooFar) {
            letFight(guard, aimed);
        } else if (attacks.of(guard)) {
            callBack(guard);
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

void walkAlong() {
    if (Player::current().vehicle() || isAnyInConvoy()) {
        orders.forget();
    } else {
        orders.update(guards, static_cast<Formation>(formation), static_cast<float>(spacing));
    }
}

void frame() {
    constexpr uint32_t placeFrames = 15;
    constexpr uint32_t thinkFrames = 30;
    constexpr float fightSeconds = 10.0F;
    if (wanted > 0) {
        spawnNext();
    }
    if (isPlayerShooting()) {
        fightLeft = fightSeconds;
    } else if (fightLeft > 0.0F) {
        fightLeft -= frameSeconds();
    }
    guards.forgetGone();
    if (guards.isEmpty()) {
        return;
    }
    if (following && !inFight && frameNumber() % placeFrames == 0) {
        walkAlong();
    }
    if (frameNumber() % thinkFrames == 0) {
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
    attacks.forgetAll();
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
    if (!guards.remove(chosen - 1)) {
        showHelp("There is no bodyguard with that number.");
    }
}

void deleteAll() {
    wanted = 0;
    if (!guards.removeAll()) {
        showHelp("There are no bodyguards.");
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

/* Everybody in the player's crew or away from it to fight, but not who belongs to a mission. */
FixedList<Person, 32> companions() {
    constexpr float radius = 200.0F;
    static FixedList<Person, 32> found;
    static int32_t crew;
    found.clear();
    crew = crewOf(Player::current());
    if (crew < 0) {
        return found;
    }
    eachNear(EntityKind::Person, radius, [](const Entity &entity) {
        const Person person = entity.asPerson();
        const bool isGuard = guards.has(person);
        if (attacks.of(person) || (crewOf(person) == crew && (isGuard || !person.isFromMission()))) {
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
            person.setInvincible(false);
            guards.forget(person);
        }
        walkAround(person);
    }
    orders.forget();
    if (people.isEmpty()) {
        showHelp("Nobody follows you.");
    }
}

void deleteCompanions() {
    const FixedList<Person, 32> people = companions();
    for (const Person &person : people) {
        person.remove();
    }
    if (people.isEmpty()) {
        showHelp("Nobody follows you.");
    }
}

/* Fills the free seats of the player's vehicle. */
void takeAlong() {
    static Vehicle vehicle;
    vehicle = Player::current().vehicle();
    guards.forgetGone();
    if (!vehicle || guards.isEmpty()) {
        showHelp("Get in a vehicle and spawn a bodyguard first.");
        return;
    }
    eachGuard([](const Person &guard) {
        const int32_t seatCount = vehicle.insideSeatCount() + seats::driver;
        for (int32_t seat = seats::passenger; seat < seatCount && guard.vehicle() != vehicle; seat++) {
            if (vehicle.isSeatFree(seat)) {
                guard.enter(vehicle, seat);
                return;
            }
        }
    });
}

void killAll() {
    eachGuard([](const Person &guard) { guard.kill(); });
    guards.forgetAll();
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
    arming.forget();
    orders.forget();
}

constexpr IntRange amountRange = {.min = 1, .max = mostGuards, .step = 1, .initial = 1};
constexpr IntRange chaseRange = {.min = 10, .max = 150, .step = 10, .initial = 60};
constexpr IntRange spacingRange = {.min = 1, .max = 8, .step = 1, .initial = 2};
constexpr IntRange chosenRange = {.min = 1, .max = mostGuards, .step = 1, .initial = 1};

const Setting settings[] = {
    {"guard_count", amount, amountRange},     {"guard_chase", chaseDistance, chaseRange},
    {"guard_weapon", weapon, weaponNames, 1}, {"guard_invincible", invincible, true},
    {"guard_attack", attackTarget, true},     {"guard_follow", following, true},
    {"guard_hold_fire", holdFire, false},     {"guard_formation", formation, formationNames, 0},
    {"guard_spacing", spacing, spacingRange}, {"guard_targets", targets, targetNames, 0},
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
        .about("They walk off and are normal people again; not those of a mission"),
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
    Toggle("Random model per guard", randomModels).about("New guards are police, emergency workers and gang members"),
    Section("Behaviour"),
    Toggle("Invincible", invincible).onChange(changeInvincible).needs(needs<Entity::invincibleNeeds>),
    Toggle("Follow me", following).onChange(changeFollowing).needs(needs<Person::followNeeds>),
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
    guards.add(person);
    if (following) {
        person.followPlayer();
    }
    makeBrave(person);
    person.setAccuracy(accuracy);
    person.setInvincible(invincible);
    arming.give(person, guardWeapon());
}

void callGuard(const Person &guard) {
    orders.forget();
    attacks.forget(guard);
    if (following) {
        guard.followPlayer();
    }
}

Person findTarget() {
    if (!mayShoot()) {
        return {};
    }
    const Person aimed = aimedPerson();
    return aimed ? aimed : currentFoes().nearestTo(Player::current());
}

bool areGuardsFighting() {
    return inFight;
}

const Feature bodyguardFeature = {.settings = settings, .init = reset, .frame = frame};

const Page bodyguardPage = {.title = "Bodyguard Menu", .items = items};
