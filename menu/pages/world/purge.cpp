#include "world/purge.hpp"

#include "common/fixed_list.hpp"
#include "originals/originals.hpp"
#include "world/disasters.hpp"
#include "world/ped_chaos.hpp"
#include "world/world.hpp"

using namespace ol;

namespace purge {

bool isOn;
bool huntsPlayer;
bool armsPeople;
bool cutsPower;

namespace {

constexpr int32_t dusk = 22; /* hours */
constexpr int32_t dawn = 6;

bool isNight(int32_t hour) {
    return hour >= dusk || hour < dawn;
}

/* --- What people bring along ------------------------------------------------------------------- */

/* More often something from the kitchen or the garage than a gun. */
constexpr Weapon weapons[] = {
    Weapon::BaseballBat, Weapon::Crowbar,    Weapon::Machete,    Weapon::ChefsKnife,
    Weapon::ClawHammer,  Weapon::ClubHammer, Weapon::GirardiES9, Weapon::FortuneAndSonMoreland850,
};

/* Gives them out to a few people at a time. A weapon arrives some frames later, and is taken in the hands then. */
class Armory {
  public:
    void update() {
        constexpr uint32_t framesBetween = 45;
        constexpr float radius = 60.0F; /* metres */
        if (!isTick(framesBetween)) {
            return;
        }
        forgetGone();
        takeInHands();
        added_ = 0;
        eachNear(EntityKind::Person, radius, [](const Entity &entity) { armory().offer(entity.asPerson()); });
    }

    void forget() { armed_.clear(); }

    static Armory &armory();

  private:
    struct Armed {
        Person person;
        Weapon weapon = Weapon::None;
        bool isReady = false;

        friend constexpr bool operator==(const Armed &a, const Armed &b) { return a.person == b.person; }
    };

    void offer(const Person &person) {
        constexpr int32_t mostAtOnce = 4;
        if (added_ >= mostAtOnce || armed_.isFull() || !person.isStreetLife() || !person.isOut() || person.isAnimal() ||
            !person.isAlive() || person.vehicle() || armed_.has({.person = person})) {
            return;
        }
        const Weapon weapon = weapons[randomBelow(count(weapons))];
        if (person.inventory().giveWeapon(weapon)) {
            armed_.add({.person = person, .weapon = weapon});
            added_++;
        }
    }

    void takeInHands() {
        for (int32_t i = 0; i < armed_.size(); i++) {
            Armed &each = armed_[i];
            if (!each.isReady) {
                each.person.inventory().equip(each.weapon);
                each.isReady = true;
            }
        }
    }

    void forgetGone() {
        for (int32_t i = armed_.size() - 1; i >= 0; i--) {
            if (!armed_[i].person || !armed_[i].person.isAlive()) {
                armed_.remove(i);
            }
        }
    }

    FixedList<Armed, 48> armed_;
    int32_t added_ = 0;
};

Armory &Armory::armory() {
    static constinit Armory only;
    return only;
}

/* --- Cars -------------------------------------------------------------------------------------- */

/* A random one of the street's own cars, not too close to the player. */
Vehicle findCar() {
    constexpr float farthest = 90.0F; /* metres */
    static int32_t found;
    static Vehicle car;
    found = 0;
    car = {};
    eachNear(EntityKind::Vehicle, farthest, [](const Entity &entity) {
        constexpr float nearest = 25.0F;
        if (entity.isStreetLife() && entity.distanceTo(Player::current()) > nearest) {
            found++;
            if (randomBelow(found) == 0) {
                car = entity.asVehicle();
            }
        }
    });
    return car;
}

/* The alarm of a parked car, or a siren where there is one. */
void makeNoise(const Vehicle &car) {
    if (!car) {
        return;
    }
    const bool isParked = !areKnown(needs<Vehicle::seatNeeds>) || car.isSeatFree(seats::driver);
    if (isParked && areKnown(needs<menu::natives::vehicleStartAlarm>)) {
        menu::natives::vehicleStartAlarm.call(car);
    }
    if (areKnown(needs<menu::natives::vehicleSiren>)) {
        menu::natives::vehicleSiren.call(car, true);
    }
}

/* Somebody breaks into a car, or sets one on fire. */
void harmCar() {
    constexpr int32_t oneIn = 3;
    const Vehicle car = findCar();
    if (!car) {
        return;
    }
    if (areKnown(needs<natives::explosion>) && randomBelow(oneIn) == 0) {
        explodeByNobodyAt(car.position(), ExplosionKind::Molotov, 1.0F);
    } else {
        makeNoise(car);
    }
}

/* All over the city at the same moment. */
void soundTheSirens() {
    constexpr float radius = 90.0F; /* metres */
    eachNear(EntityKind::Vehicle, radius, [](const Entity &entity) {
        if (entity.isStreetLife()) {
            makeNoise(entity.asVehicle());
        }
    });
}

/* --- The night --------------------------------------------------------------------------------- */

class Night {
  public:
    void update() {
        if (isOn && !isRunning_) {
            begin();
        } else if (!isOn && isRunning_) {
            end("The purge is over.");
        }
        if (!isRunning_) {
            return;
        }
        const TimeOfDay now = World::time();
        if (isNight(now.hour)) {
            isDark_ = true;
        } else if (isDark_ || tickNumber() - since_ > settleFrames) {
            isOn = false;
            end("~y~The sun is up. You lived through the purge.~s~");
            return;
        }
        goOn(now);
    }

    void forget() {
        *this = {};
        Armory::armory().forget();
    }

  private:
    static constexpr uint32_t settleFrames = 120; /* until the clock of the game shows the new time */

    void begin() {
        isRunning_ = true;
        isDark_ = false;
        since_ = tickNumber();
        nextCar_ = since_ + settleFrames;
        if (!isNight(World::time().hour)) {
            pickHour(dusk);
        }
        soundTheSirens();
        showHelp("~r~The purge has begun.~s~ Until 06:00 nothing is a crime.");
    }

    void end(const char *text) {
        forget();
        showHelp(text);
    }

    void goOn(const TimeOfDay &now) {
        constexpr int32_t soonest = 150; /* frames between two cars */
        constexpr int32_t random = 240;
        pedChaos::purgeNow(huntsPlayer);
        if (cutsPower) {
            powerCut::useNow();
        }
        if (armsPeople && areKnown(needs<Inventory::weaponNeeds>)) {
            Armory::armory().update();
        }
        if (tickNumber() >= nextCar_) {
            nextCar_ = tickNumber() + static_cast<uint32_t>(soonest + randomBelow(random));
            harmCar();
        }
        if (isDark_) {
            showClock(now);
        }
    }

    static void showClock(const TimeOfDay &now) {
        constexpr int32_t hourMinutes = 60;
        constexpr int32_t hours = 24;
        const int32_t left = ((((dawn + hours - now.hour) % hours) * hourMinutes) - now.minute);
        char text[48];
        TextWriter(text).append(left / hourMinutes, " h ", left % hourMinutes, " min until the sun is up");
        originals::showLine("PURGE NIGHT", originals::red, text);
    }

    bool isRunning_ = false;
    bool isDark_ = false; /* the clock has shown the night */
    uint32_t since_ = 0;  /* frame */
    uint32_t nextCar_ = 0;
};

Night night;

constexpr Setting settings[] = {
    {"purge_hunts_me", huntsPlayer, true},
    {"purge_arms_people", armsPeople, true},
    {"purge_cuts_power", cutsPower, true},
};

} // namespace

} // namespace purge

const Feature purgeFeature = {
    .settings = purge::settings,
    .init =
        [] {
            purge::isOn = false;
            purge::night.forget();
        },
    .frame = [] { purge::night.update(); },
};
