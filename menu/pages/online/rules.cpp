#include "online/rules.hpp"

#include "common/slow_motion.hpp"
#include "self/self.hpp"
#include "weapon/carried.hpp"
#include "world/density.hpp"

using namespace ol;

namespace lan {

namespace {

constexpr float kmh = 3.6F;

bool isSafe;
bool hasEndlessAmmo;

EntitySwitch safeSwitch(isSafe, [](const Entity &player, bool on) { player.setInvincible(on); });
EntitySwitch ammoSwitch(hasEndlessAmmo,
                        [](const Entity &player, bool on) { menu::natives::pedInfiniteAmmo.call(player, on); });

void updateSwitches(const Player &player) {
    if (areKnown(needs<Entity::invincibleNeeds>)) {
        safeSwitch.update(player);
    }
    if (menu::natives::pedInfiniteAmmo.isKnown()) {
        ammoSwitch.update(player);
    }
}

void keepPoliceAway(const Player &player) {
    if (menu::natives::crimesIgnore.isKnown()) {
        menu::natives::crimesIgnore.call(player, true); /* for this frame */
    }
    if (areKnown(needs<Player::wantedNeeds>) && player.wantedLevel() > 0) {
        player.setWantedLevel(0);
    }
}

void putGunAway(const Player &player) {
    constexpr uint32_t between = 8;
    constexpr uint32_t betweenNotes = 300;
    constexpr auto bareHands = static_cast<Weapon>(0xa2719263);
    static uint32_t toldAt;
    if (!isTick(between) || !areKnown(needs<Inventory::weaponNeeds>) || !isGun(player.inventory().currentWeapon())) {
        return;
    }
    player.inventory().equip(bareHands);
    if (toldAt == 0 || tickNumber() - toldAt > betweenNotes) {
        toldAt = tickNumber();
        showHelp("Guns are not allowed here.");
    }
}

/* --- Cars --- */

/* Only the one who drives changes how it moves. */
bool isDriving(const Player &player) {
    return menu::natives::pedSeat.isKnown() && menu::natives::pedSeat.call<int32_t>(player) == seats::driver;
}

void pushCar(const Vehicle &vehicle, uint16_t kind) {
    constexpr struct {
        float power; /* metres per second, in each second */
        float most;  /* km/h */
    } kinds[] = {{.power = 7.0F, .most = 280.0F}, {.power = 20.0F, .most = 480.0F}};
    constexpr float rolling = 4.0F;
    constexpr float onGround = 1.6F; /* metres */
    const auto &[power, most] = kinds[kind - 1];
    const float speed = vehicle.velocity().dot(vehicle.forward());
    if (padInput().isHeld(buttons::r2) && speed > rolling && speed * kmh < most && vehicle.height() < onGround) {
        vehicle.push(vehicle.forward(), power * frameSeconds());
    }
}

void holdSpeed(const Vehicle &vehicle, uint16_t limit) {
    Vec3 velocity = vehicle.velocity();
    const float speed = velocity.horizontalLength() * kmh;
    const auto most = static_cast<float>(limit);
    if (speed > most) {
        velocity.x *= most / speed;
        velocity.y *= most / speed;
        vehicle.setVelocity(velocity);
    }
}

void followCarRules(const Player &player, const Vehicle &vehicle) {
    const uint16_t kind = ruleNow(XL_RULE_CARS);
    const uint16_t limit = ruleNow(XL_RULE_LIMIT);
    if ((kind == 0 && limit == 0) || !areKnown(needs<Entity::velocityNeeds>) || !isDriving(player)) {
        return;
    }
    if (kind != 0) {
        pushCar(vehicle, kind);
    }
    if (limit != 0) {
        holdSpeed(vehicle, limit);
    }
}

/* --- The clock --- */

/* The game sets its own pace again now and then. 0 for the one of the player's own menu. */
void keepPace(int32_t wanted) {
    constexpr uint32_t between = 30;
    static int32_t applied;
    if (!areKnown(needs<World::minuteNeeds>) || (wanted == applied && (wanted == 0 || !isTick(between)))) {
        return;
    }
    World::setMinuteLength(wanted != 0 ? wanted : World::normalMinute);
    applied = wanted;
}

int32_t minuteNow() {
    constexpr int32_t stands = 2;
    constexpr int32_t realMinute = 60000;
    constexpr int32_t dayMinutes = 24 * 60;
    if (!hasHostTime()) {
        return 0;
    }
    return ruleNow(XL_RULE_TIME) == stands ? World::endlessMinute
                                           : int32_t{ruleNow(XL_RULE_DAY)} * realMinute / dayMinutes;
}

int32_t streetsNow(int32_t own) {
    constexpr int32_t limits[] = {0, 20, noStreetLimit};
    const uint16_t rule = ruleNow(XL_RULE_STREETS);
    return rule == 0 || rule > count(limits) ? own : limits[rule - 1];
}

} // namespace

uint16_t ruleNow(xl_rule rule) {
    return online::status().rules[rule];
}

bool hasHostTime() {
    return ruleNow(XL_RULE_TIME) != 0;
}

bool isAdmin() {
    return online::status().level >= XL_ADMIN;
}

void followRules(const Player &player, int32_t streets) {
    constexpr uint16_t whole = 100; /* percent */
    const Vehicle vehicle = player.vehicle();
    isSafe = ruleNow(XL_RULE_DEATH) != 0;
    hasEndlessAmmo = ruleNow(XL_RULE_AMMO) != 0;
    updateSwitches(player);
    gameJump = ruleNow(XL_RULE_JUMP);
    gameRun = ruleNow(XL_RULE_RUN);
    streetLimit = streetsNow(streets);
    keepPace(minuteNow());
    if (ruleNow(XL_RULE_POLICE) != 0) {
        keepPoliceAway(player);
    }
    if (ruleNow(XL_RULE_GUNS) != 0) {
        putGunAway(player);
    }
    if (vehicle) {
        followCarRules(player, vehicle);
    }
    if (ruleNow(XL_RULE_SPEED) < whole && menu::natives::timeScale.isKnown()) {
        slowMotion::useNow(static_cast<float>(ruleNow(XL_RULE_SPEED)) / static_cast<float>(whole));
    }
}

void forgetRules() {
    isSafe = false;
    hasEndlessAmmo = false;
    updateSwitches(Player::current());
    gameJump = 0;
    gameRun = 1;
    streetLimit = noStreetLimit;
    keepPace(0);
}

} // namespace lan
